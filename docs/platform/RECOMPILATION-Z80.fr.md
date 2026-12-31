# Recompilation Z80 — contexte permanent et plan de reprise

Audit initial du 28 décembre 2026 ; révisions vérifiées pour Z3bis : deepeel `3ca0ab6b` (cette mise à jour ne touche que la documentation) et m0boy `8b8d1997` dans `../m0boy` (Z2bis entre `f3c438b2` et `13bfa3be`, Z3bis au commit `8b8d1997`). Les essais utilisent les constructions locales existantes. Ces révisions repèrent les sources lues, sans garantir la provenance des binaires.

**Plan clos au 31 décembre 2026** (Z0 à Z5 faits, journaux ci-dessous). Limites : le portage ne compte pas les cycles
(un écran rythmé par le seul calcul passe instantanément) ; le code Z80 de la ROM du Neo Geo et le code en RAM
(`emit_ram_code`) restent hors portage, faute d’un temps compté par bloc droit ; le coût restant est dominé par
l’image (Z6, composition vidéo, hors de ce plan). Prochaine action : aucune.

## Un seul Z80 (règle du 30 décembre 2026)

Vérifié : interpréteur, décodeur et traducteur sont uniques, deepeel compris (`src/cpu/z80/` utilise ceux de m0boy).
Version portage : seulement le code ROM des Sega 8 bits. **Restent hors portage** : le code ROM Z80 de la Neo Geo
(`z80_emitter.cpp`, mode précis) et tout le code en RAM (`emit_ram_code` : Mega Drive, NGP, Neo Geo, SG), qui
synchronise à chaque instruction. Le portage ne compte pas de cycles ; un pilote sonore cadence pourtant son DAC avec
eux, et sa boucle `z80_run` avance jusqu'à une date. Il faut donc d'abord un temps compté par bloc droit (option du
traducteur commun), puis le mesurer sur la Mega Drive avec `desync audible` contre le mode précis.

## Ce qui existe

L’[audit transversal](../RECOMPILATION-AUDIT.fr.md) et le [bilan Sega 8 bits](sega8/RECOMPILATION.fr.md) décrivent un état antérieur. Le chantier Z2 de mutualisation de l’émetteur a déjà abouti pour les sept cibles ci-dessous. Neo Geo utilise le traducteur commun et Mega Drive et NGP savent traduire le code sonore en RAM. La présence d’un interpréteur ne suffit donc plus à classer une cible. Les anciennes mesures de coût restent à refaire.

- **Découverte dans deepeel.** Partir de la [norme de couverture](../COUVERTURE.fr.md), de `src/cpu/z80/`, `src/mach/sega_machine.c`, `src/platform/sega/closure.c` et `src/explore/core.c`. Conserver les vues de banques et de slots, les cibles indirectes, la provenance des copies et la distinction entre exécution et exploration forcée. Pour les coprocesseurs, suivre aussi `src/mach/{mdmach,ngpmach,neogeo_machine}.c`.
- **Échange.** Le générateur lit la [couverture deepeel v1](../m0boy-consommation.fr.md). Préserver adresse invitée, contexte et octets du code en RAM. Dans deepeel, utiliser `dp_rom_index` pour indexer la ROM. Dans m0boy, `z80tr::Loc` associe une page logique à un PC de 16 bits. Une page peut désigner une version de RAM. Ne jamais utiliser cette clé comme index ROM.
- **Traduction dans m0boy.** Lire `recompiler/include/m0boy/cpu/z80/translate.h`, puis `recompiler/src/cpu/z80/{decoder,translate,ram_code}.cpp`. L’interface `Platform` spécialise la lecture, les destinations, les gardes et l’aiguillage. Le traducteur forme des régions C, analyse les drapeaux vivants et regroupe les cycles en mode rapide. Les contrats d’exécution sont dans `targets/common/runtime/{z80_region,z80_ram,sg_gen}.h`. Les chemins de référence et rapide restent dans `targets/sg1000/runtime/`.
- **Frontière.** Le SM83 de GB/GBC possède sa propre sémantique malgré des encodages communs. Pour les trois machines à coprocesseur, évaluer séparément le Z80 et le processeur principal.

### État par cible

Chemins relatifs à `../m0boy/recompiler/src/system/`. La dernière colonne indique ce qui reste à prouver au-delà des essais ci-dessous.

| Cible | Chemin constaté | Cas décisif à couvrir |
|---|---|---|
| SG-1000 | `sg1000/emitter.cpp`, `SegaPlatform`, `--sg1000-port` | HALT, réveil sur IRQ vidéo et écriture PSG autour de l’attente |
| Master System | même émetteur, `--sms-port` | écriture du mapper suivie d’une exécution dans la fenêtre modifiée, IRQ de ligne |
| Game Gear | même émetteur, `--gg-port` | changement de page, entrée Start et sortie stéréo au bon instant |
| MSX1 | même émetteur, `--msx-port`, bus et BIOS MSX | deux slots au même PC, passage BIOS/cartouche et retour après commutation |
| Neo Geo | `neogeo/z80_emitter.cpp`, `NeoPlatform`, profils M1 et SM1 | distinguer les deux sources et les banques, commande sonore, NMI et réponse au 68000 |
| Mega Drive | `megadrive/generator.cpp`, `emit_ram_code`, 8 Kio, `md_full_z80.c` | chargement puis remplacement du pilote, arbitrage du bus, reset et écritures YM2612 |
| NGP/NGPC | `ngp/generator.cpp`, 4 Kio, `ngp_z80_gen.c` si traduction effective | modification par le TLCS-900H, réveil et ordre des accès au PSG |

Les deux lecteurs de code RAM dédupliquent par adresse et octets et écartent notamment les instructions de plus de quatre octets ou à cheval sur la fin du tampon. `ram_code.cpp` borne les images à 16 pages. Mesurer les omissions et vérifier le repli avant de modifier ces limites. Ce sont des choix logiciels.

## Deux modes à conserver

1. [Machine fidèle](../RECOMPILATION-MODELE-SATURN.fr.md). Conserver le bus, les périphériques et les échéances. Comparer interpréteur, régions précises puis rapides avec les mêmes entrées. Vérifier les octets et la vue avant exécution, sortir au changement de contexte et réinjecter les manques observés à la génération suivante.
2. [Portage natif](../RECOMPILATION-PORTAGE.fr.md). Sur les quatre Z80 principaux, le mode optionnel émet déjà des appels directs, spécialise des ports constants et reconnaît des attentes consignées dans `port_waits.txt`. Il reste des régions et un chemin générique `sg_op` dans `translate.cpp`. Vérifier fonction par fonction les registres locaux, les retours, les attentes et les interruptions. Pour le son, établir séparément la synchronisation avec l’hôte avant de supprimer du comptage de cycles. Une option de portage du CPU principal ne prouve rien sur le Z80 sonore.

Garder une seule fenêtre et les services communs de m0boy dans les deux modes. Toute divergence d’état, de temps, d’image ou de son passe par `deepeel desync` contre une référence. Si un domaine manque, étendre desync de façon générique, tester sur la capture et commiter le diagnostic. Aucun correctif par jeu.

## Plan vérifiable

| Étape | Travail et condition de sortie |
|---|---|
| Z1 — chaîne complète | Générer une fixture SMS avec deux banques donnant des résultats distincts au même PC. Utiliser le véritable export deepeel puis régénérer le projet avec `--coverage`. Vérifier les deux contextes dans l’export, les deux destinations dans le C et le résultat après commutation dans les trois exécutions. Ajouter le cas au test de boucle de couverture. **Fait le 28 décembre** (`cov_loop_sms_bank`, journal ci-dessous). |
| Z2 — fidélité commune | Décliner les cas des quatre premières lignes. Ajouter EI différé, HALT, préfixes DD/FD-CB, répétitions interrompues et pile de retour modifiée. Exiger la même première suite d’évènements et les mêmes états aux échéances en interprété, précis et rapide. **Fait le 28 décembre** (`tests/z80_fidelity.py`, journal ci-dessous). |
| Z3 — son | Commencer par Mega Drive puis NGP et Neo Geo. Prouver qu’une région est réellement exécutée, invalider une version, observer le repli puis la retraduction. Pour Neo Geo changer la banque à PC identique. Comparer commandes, IRQ/NMI, réponses et audio avec la référence. Tester aussi une couverture vide et la saturation des pages. |
| Z4 — portage | Sur SG-1000 puis SMS, GG et MSX, relever les appels indirects, les attentes manquées et les opérations génériques les plus exécutées. Convertir une fonction à la fois, valider aux frontières observables et garder le mode fidèle sélectionnable. N’étendre au son qu’après Z3. |
| Z5 — campagne | Rejouer à entrées fixes hors dépôt, mesurer à durée et options identiques. Publier par cible les instructions couvertes, compilées, exécutées en natif, génériques et interprétées, les causes de repli, les attentes, le coût CPU et le coût vidéo/audio séparés. Distinguer les compteurs statiques des compteurs dynamiques. |

Pour chaque étape, ajouter ici les deux révisions, la construction utilisée, les commandes, les résultats et le prochain cas reproductible. Reporter les détails propres à la machine dans son journal. Générer les fixtures dans le répertoire de construction. Pour un TAS, résoudre ses métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py` et arrêter si la résolution échoue.

## Manques relevés à la relecture (28 décembre 2026)

Relecture du code de m0boy `b54d0a91`, sans exécution nouvelle. « À vérifier » désigne une hypothèse non démontrée.

### Ce que le plan ci-dessus ne disait pas

| Manque | Constat dans le code | À faire |
|---|---|---|
| Code en RAM des Sega 8 bits et MSX | Le runtime interprète tout PC ≥ `$C000`. `--ram-image` compile un instantané GG/SMS, documenté comme expérimental et divergent (`MULTI_SYSTEM.fr.md`). `emit_ram_code` ne sert qu'à la Mega Drive et à la NGP. | Traduire ces lignes RAM de la couverture avec `emit_ram_code` (gardes d'octets), pour SG-1000, SMS, GG, MSX et la RAM de cartouche. Retirer `--ram-image` une fois couvert. **Fait Z3bis :** `sg_z80_ram.c`/`sg_z80_ram.h`, runtime `sg1000.c`/`gg.c` et générateur Sega/MSX ; `--ram-image` retiré. |
| RAM du Z80 Neo Geo | `NeoPlatform::fits` refuse PC ≥ `$F800`. | Mesurer ce que M1 et SM1 y exécutent ; même traitement par version de RAM si c'est non nul. **Fait Z3bis :** `sound_ram.c` et `neogeo_z80_ram.h` compilent la RAM F800-FFFF, couverture v1 et tests Neo Geo. |
| Miroir et fenêtre du Z80 Mega Drive | La génération écarte toute adresse ≥ `$2000` : miroir `$2000–$3FFF` et fenêtre 68000 `$8000–$FFFF` restent interprétés. | Replier le miroir sur la RAM ; compter les exécutions par la fenêtre avant de décider. **Fait Z3bis :** miroir 2000-3FFF compilé (`md_z80_ram.h`, doublage des entrées) et testé par `z80_ram_code` ; la fenêtre `$8000-$FFFF` (fenêtre 68000 banquée) n'est pas compilée par `emit_ram_code` et reste interprétée, limite consignée. |
| Opérandes automodifiés | À une adresse, un opcode vu avec trois opérandes ou plus est exclu (`variants < 3`) ; au-delà de 16 pages, l'instruction est perdue sans compteur. | Lire l'opérande patché en RAM à l'exécution au lieu d'exclure ; publier les deux compteurs d'omission. **Fait Z3bis :** au-delà de deux variantes, garde sur le premier octet et `sg_ram_op` décode/exécute les octets vivants ; compteurs `patched`, `omitted variants`, `omitted pages` imprimés ; `z80_ram_code` vérifie le cas à quatre variantes. |
| MEMPTR/WZ | Non modélisé : `BIT n,(HL)` a des bits X/Y faux (66 tests ZEXALL sur 67). | Ajouter WZ au cœur commun et au traducteur, calculé seulement quand un `BIT n,(HL)` peut le lire ; mesurer le coût. **Fait Z2bis** (`8ab12f58`) ; **correction :** le décompte 66/67 ZEXALL n'a pas été vérifié, aucun corpus externe n'étant présent (CTest skip 77). Coût non mesuré. |
| Autres cas non documentés du Z80 | À vérifier : X/Y de `SCF`/`CCF` après une instruction qui n'écrit pas F (registre Q), `PV` de `LD A,I`/`LD A,R` interrompu, drapeaux des répétitions de blocs interrompues. | Tests écrits d'après la documentation, puis corrigés dans le cœur et les trois chemins. **Fait Z2bis** (`51b6b2f9`, `c2a64794`, `7b009d73`), tests cœur et fidélité. |
| Modes d'interruption | IM 0 avec une instruction autre que `RST` met la CPU en faute. | Vérifier le vecteur IM 0/IM 2 fourni par chaque machine ; NMI pendant `HALT`, juste après `EI`, et pendant une répétition. **Fait Z2bis** (`19e5ed17`) : IM 0 général par `z80_im0`, NMI avant l'instruction suivant `EI`, six scénarios `z80_interrupts.py`. |
| Temps du bus MSX | Aucune trace de l'état d'attente ajouté à chaque cycle M1 sur MSX. À vérifier contre la documentation MSX. | S'il manque : le compter dans l'interpréteur, le chemin rapide et le traducteur, via un paramètre de `Platform`. **Fait Z2bis** (`1a3fcdb8`) : un état par M1 (deux pour CB/ED/DD/FD), `Z80_MSX_WAIT` et `Platform::m1_wait()` ; `test_z80_msx_wait` et deepeel 20/20. |
| Temps du bus Mega Drive | À vérifier : pénalité d'accès du Z80 au bus 68000 et au VDP, effet sur le 68000. | Test d'après la documentation Sega avant tout changement. **Fait Z2bis** (`8788025d`) : 3 T-states par accès `$8000-$FFFF` ou `$7F00-$7FFF` (`MD_Z80_BUS_WAIT`, moyenne matérielle 2–5), `megadrive_full_bus` ; **limite :** effet sur le 68000 non modélisé. |
| Latence d'interruption du mode rapide | Synchronisation aux têtes de boucle ; `sync_cycles` la borne seulement s'il est posé. | Mesurer le retard maximal par cible et consigner la borne retenue. **Non fait** après Z2bis/Z3bis : toujours à mesurer par cible. |

### Vérification à outiller

- **Référence CPU.** Les résultats ZEXDOC/ZEXALL cités dans `MULTI_SYSTEM.fr.md` n'ont pas de test dans `tests/`.
  Ajouter un CTest qui prend le corpus par une variable d'environnement (ZEXALL ou SingleStepTests Z80, hors dépôt,
  « skip » sans lui) et qui le passe en interprété, précis et rapide. `test_z80_fast` ne compare pas le code **généré**.
  **Correction Z1bis :** le CTest `z80_reference_corpus` (`tests/test_z80_reference.py`, `tests/test_z80_corpus.cpp`)
  lit `M0BOY_Z80_CORPUS` ou `Z80_CORPUS` (JSON SingleStepTests ou `.com` CP/M, skip 77 sans corpus) et compare
  `z80_step` (interpréteur de référence) au chemin rapide `z80_step_fast`. Il ne teste pas le code **généré**
  précis/rapide ; ce sont `z80_diff_<cible>` qui le couvrent. Seul un corpus synthétique JSON/`.com` a été essayé ;
  le fichier ZEXALL `.sms` hors dépôt n'est pas accepté par le harnais `.com`.
- **Différentiel du code généré.** Un test à graine fixe par cible : programmes aléatoires avec appels, sauts
  indirects, `DD`/`FD`/`CB`/`ED`, écritures de banque et code écrit en RAM, interruptions à des échéances
  aléatoires, couverture complète puis amincie ; même empreinte d'état qu'avec l'interpréteur. La Neo Geo en a un
  (`tests/test_neogeo_z80_random.py`) : le généraliser dans un module partagé, pas le copier sept fois.
  **Fait Z1bis :** `tests/z80_diff.py` couvre les sept cibles (graine 1 en CTest), avec plein/aminci, export des
  manques et régénération sans reste ; `test_neogeo_z80_random.py` est devenu un wrapper de quatre graines.
- **Retour de couverture.** Les quatre Z80 principaux et les trois coprocesseurs ont un export v1. Ajouter par cible
  le test « profil aminci → manques exportés → régénération → plus de manque ». **Fait Z1bis** dans `z80_diff.py`.

### Conformité commune à tenir (conventions des plateformes)

Remplir ce tableau par cible, chaque case renvoyant à un test ou à une justification écrite : lecture de la
couverture v1 ; export v1 par le programme recompilé ; traduction par régions à empreinte égale à l'interpréteur ;
traducteur unique ; instructions hôte par instruction invitée ; aucune analyse statique dans `m0recomp`.
Il reste plusieurs lecteurs du Z80 (`decoder.cpp`, `z80.c`, `z80_fast.h`, `translate.cpp`) : toute correction
d'instruction doit les couvrir tous, avec le test différentiel comme preuve.

### Performances

Les chiffres 8,6 et 11 instructions hôte du bilan Sega datent du 26 décembre et ne couvrent pas les sept cibles.
Mesurer avec `tests/bench_platforms.py` (deepeel) avant et après chaque étape, sans LTO (`--no-lto`, ajouté en Z0)
et avec (défaut, `M0BOY_LTO=ON` dans les projets générés), et consigner aussi les reculs. Le relevé de départ est
dans le journal Z0 ci-dessous. **Correction Z0 :** `md` et `ngp` du script mesurent respectivement le 68000 et le
TLCS-900H principaux, pas leur Z80 son ; seul `neogeo` mesure un Z80 son (M-ROM). Un banc Z80 son pour Mega Drive
et NGP reste donc à écrire avant de conclure sur ces deux coprocesseurs (Z3). Le script ne ventile pas non plus le
temps entre CPU, vidéo et son : cette mesure séparée reste à outiller (Z6). Pour les coprocesseurs, compter la part
des instructions réellement exécutées en natif, pas seulement compilées.

## Étapes ajoutées

| Étape | Travail et condition de sortie |
|---|---|
| Z0 — base saine (avant Z1) | Partir de `origin/main` à jour (le Z80 Neo Geo y change : reprise à toute instruction, compteur R différé). Reconstruire `m0recomp`, refaire le relevé de vérification, relever les coûts des sept cibles. **Fait le 28 décembre** (journal ci-dessous). |
| Z1bis — filet | CTest de référence CPU et différentiel commun du code généré. Sortie : les sept cibles passent, ou chaque échec a un cas réduit. **Fait le 28 décembre** (journal ci-dessous ; corpus externe non fourni, CTest en skip 77). |
| Z2bis — CPU | MEMPTR, cas non documentés, modes d'interruption, temps MSX et Mega Drive. Un point par commit, test d'abord. **Fait le 28 décembre** (journal ci-dessous ; ZEXALL externe non vérifié). |
| Z3bis — code en RAM | `emit_ram_code` pour les Sega 8 bits, MSX et la Neo Geo ; miroir Mega Drive ; opérandes patchés. Sortie : aucune exécution RAM couverte ne reste interprétée sans motif compté. **Fait le 28 décembre** (journal ci-dessous ; `--ram-image` retiré). |
| Z6 — coût | Après la fidélité : profiler les cibles par ordre de coût, baisser les instructions hôte, à empreintes égales. |

Ordre : Z0, Z1, Z1bis, Z2, Z2bis, Z3bis, Z3, Z4, Z5, Z6.

## Consignes à l'exécutant

- Une étape à la fois, puis relecture. Travailler dans un worktree à part, sans `push` ; signer
  `Co-Authored-By: DeepSeek <noreply@deepseek.com>`.
- Aucune ROM, BIOS, couverture de jeu ni corpus externe dans les dépôts. Aucun code d'un autre émulateur.
- Ne jamais mettre à jour une empreinte ou une référence de banc pour faire passer un test sans expliquer l'écart.
- Compiler avec `-j1`, sans LTO, tests avec `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`.
- Annoncer ce qui n'a pas été essayé ; un cas décliné par le chemin rapide ne compte pas comme réussi.

## Journal de vérification — 28 décembre 2026

Depuis la racine de deepeel, avec les binaires déjà construits et les scripts de m0boy.

```bash
ctest --test-dir build -R 'z80|msx|sms' -E 'bench|cov_loop' --output-on-failure
../m0boy/build/bin/test_z80_execution
../m0boy/build/bin/test_z80_fast
work=$(mktemp -d)
for p in sg1000 sms gg msx; do
    python3 "../m0boy/tests/test_${p}_port.py" "$PWD/build/bin/m0recomp" "$work/$p" || break
done
```

- Deepeel, 20/20 en 19,11 s. Les boucles de couverture et les bancs de performance sont exclus de ce relevé.
- m0boy, référence CPU réussie. Chemin rapide, 39 328 cas comparés, 42 592 déclinés, zéro échec. Les cas déclinés ne comptent pas comme des exécutions rapides validées.
- Les quatre scripts de portage synthétiques passent avec **`build/bin/m0recomp` de deepeel**. Avec `../m0boy/build/bin/m0recomp`, les quatre échouent dès la lecture du profil. Ce binaire attend encore `m0boy.<système>.coverage.v[12]` alors que les sources et fixtures utilisent deepeel v1. Vérifier le binaire avant toute analyse CPU.
- Les trois coprocesseurs ont fait l’objet d’une lecture de code uniquement. À reprendre avec `megadrive_z80_native`, `ngp_end_to_end` et `neogeo_native_parity` après reconstruction cohérente, puis compléter les assertions Z3. Aucune mesure sur ROM réelle ni validation matérielle dans cette passe.

## Journal Z0 et Z1 — 28 décembre 2026

### Z0 — base saine, vérification et coûts des sept cibles

**Révisions et constructions.** Deepeel `d2a995032e757a7e999f770e539927434209e845` (`origin/master`, `ds-zplan-1228`) et m0boy `7b3ead9f05d8e8311618fdab8c5d375838bc1567` (`origin/main`, `ds-zplan-1228`) ; le changement Neo Geo Z80 de `648d1615` est donc bien présent (`options.entry_all = true` et `options.defer_refresh = true` dans `recompiler/src/system/neogeo/z80_emitter.cpp`). Constructions dans le dossier de travail uniquement, avec `TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp`, `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`, `CMAKE_BUILD_PARALLEL_LEVEL=1`, `-j1`, précédées de l’attente `pgrep -x cc1plus` + `pgrep -x cc1` < 2 et lancées sous `systemd-run --user --scope -q --slice=claude.slice nice`. Machine : AMD Ryzen 7 PRO 6850H (16 CPU), 14 Go libres au départ.

```bash
cd /run/media/m/Windows/nights/ds/zplan/m0boy
cmake -G Ninja -B build . -DBUILD_TESTS=ON -DM0BOY_LTO=OFF -DCMAKE_BUILD_TYPE=Release
systemd-run --user --scope -q --slice=claude.slice nice ninja -j1 -C build \
    m0recomp test_z80_execution test_z80_fast m68k_forms_ng_test ngp_host
cd ../memscan
cmake -G Ninja -B build . -DBUILD_TESTS=ON -DDP_LTO=OFF -DCMAKE_BUILD_TYPE=Release
systemd-run --user --scope -q --slice=claude.slice nice ninja -j1 -C build \
    deepeel m0recomp fixtures test_z80 test_z80_stores test_msx test_msx_bios \
    msx_bios_reference msx_bios_instrumented
```

m0boy a été configuré par défaut avec **Clang 23.1.1** (`M0BOY_PREFER_CLANG=ON`), deepeel avec **GCC 16.2.1**, sans LTO. SHA-256 : `m0boy/build/bin/m0recomp` `903e55c13f93e99944c1d72cacafcf3d32610eb2cc40dcfbd1350e403ec75f23` ; `memscan/build/bin/m0recomp` `3fa019375c2b013f441ed7b8fd5564d76ba908d84ef03a9553df59e763e134d8` ; `memscan/build/deepeel` `c288d9eca350aad4d7eed8a4c5733e9da0f00832abc98d27e7ed8fe87e00fc36` ; `test_z80_execution` `acf45f589e7af7f570b81d34c6914002ae6890bd47ea94cc4d07c6cb8435b3ad` ; `test_z80_fast` `491e6978a256bd9bf4e1d1b4f4f620cf412d03a92ff6bf78e041407e1baa7357`.

**Relevé de vérification (base Z0).** Le binaire `m0boy/build/bin/m0recomp` reconstruit n’est plus l’ancien binaire au profil texte : les quatre scripts de portage passent avec lui aussi.

```bash
cd /run/media/m/Windows/nights/ds/zplan/memscan
ctest --test-dir build -R 'z80|msx|sms' -E 'bench|cov_loop' --output-on-failure
# 100% tests passed out of 20, Total Test time (real) = 20.02 sec
../m0boy/build/bin/test_z80_execution
# Z80 arithmetic, prefixes, timing, interrupts and bus: ok
../m0boy/build/bin/test_z80_fast
# z80_fast: 39328 cases compared, 42592 declined, 0 failure(s)
cd /run/media/m/Windows/nights/ds/zplan
for p in sg1000 sms gg msx; do
  python3 "m0boy/tests/test_${p}_port.py" "$PWD/memscan/build/bin/m0recomp" "$PWD/tmp/z0-ports-dp/$p"
  python3 "m0boy/tests/test_${p}_port.py" "$PWD/m0boy/build/bin/m0recomp" "$PWD/tmp/z0-ports-m0/$p"
done
# sg1000 port ok / sms port ok / gg port ok / msx port ok, deux fois
ctest --test-dir m0boy/build -R '^(megadrive_z80_native|ngp_end_to_end|neogeo_native_parity)$' --output-on-failure
# 3/3 passed: ngp_end_to_end 72.79 s, megadrive_z80_native 8.69 s, neogeo_native_parity 53.81 s (135.29 s)
python3 m0boy/tests/test_neogeo_z80_random.py m0boy/build/bin/m0recomp
# neogeo z80 random seed 1..4 ok (172, 170, 174, 170 heads), neogeo z80 random: ok
```

Les tests de portage compilent avec `CMAKE_BUILD_PARALLEL_LEVEL=1` sous `systemd-run ... nice` ; les tests `core_*` de deepeel restent sans compilation. Aucun échec, aucune divergence à traquer avec `desync` dans ce relevé.

**Coûts des sept cibles (fixtures synthétiques, `perf stat -e instructions:u`, observations d’outil, pas mesures matérielles).** Le script `tests/bench_platforms.py` construisait par défaut les projets générés avec LTO (`M0BOY_LTO=ON` dans `m0boy_optimise.cmake`) et n’offrait pas de bascule ; l’option `--no-lto` a été ajoutée en Z0 (`NO_LTO` transmet `-DM0BOY_LTO=OFF`) et le défaut reste inchangé. Commandes (mêmes binaires, `--work` distincts) :

```bash
python3 memscan/tests/bench_platforms.py --m0recomp "$PWD/memscan/build/bin/m0recomp" \
  --deepeel "$PWD/memscan/build/deepeel" --work "$PWD/tmp/z0-bench-nolto" \
  sg1000 sms gg msx md neogeo ngp
python3 memscan/tests/bench_platforms.py --no-lto --m0recomp "$PWD/memscan/build/bin/m0recomp" \
  --deepeel "$PWD/memscan/build/deepeel" --work "$PWD/tmp/z0-bench-sans-lto" \
  sg1000 sms gg msx md neogeo ngp
```

| Cible | Avec LTO (défaut) hôte/invitée | Interpréteur | Réf. `bench_reference.json` | Écart natif | Sans LTO hôte/invitée | Interpréteur | Écart natif vs réf. |
|---|---:|---:|---:|---:|---:|---:|---:|
| SG-1000 | 13,443714863953227 | 78,44029682932315 | 13,45 | −0,05 % | 12,66242410613897 | 81,09912300427254 | −5,85 % |
| Master System | 16,233900747545707 | 82,12510132396649 | 16,24 | −0,04 % | 15,566108259029091 | 82,34202467801495 | −4,15 % |
| Game Gear | 16,233900747545707 | 82,12514635684049 | 16,24 | −0,04 % | 15,565342700171126 | 82,34220480951095 | −4,15 % |
| MSX | 17,00182080267051 | 80,5510962749412 | 17,25 | −1,44 % | 16,88096502541537 | 81,21250284500417 | −2,14 % |
| Mega Drive (68000) | 30,1859375 | 273,22078125 | 30,21 | −0,08 % | 30,18640625 | 275,523828125 | −0,08 % |
| Neo Geo (Z80 son) | 21,19279600473553 | 104,83671941976132 | 21,19 | +0,01 % | 21,23884496577626 | 124,05621402424919 | +0,23 % |
| NGP (TLCS-900H) | 26,241968230911805 | 297,93593385546376 | 26,35 | −0,41 % | 24,95236782982771 | 268,63991112965437 | −5,30 % |
| Neo Geo 68000 | non mesuré en Z0 | — | 21,61 | — | non mesuré en Z0 | — | — |

Invités comptés par le script (inchangés entre les deux passes) : SG-1000 22 235, SMS et GG 22 206, MSX 13 181, MD 12 800, Neo Geo Z80 73 487, NGP 1 164 843. Aucune référence `tests/bench_reference.json` n’a été modifiée. Écarts relevés : le défaut LTO est plus coûteux sur SG-1000/SMS/GG/MSX/NGP que sans LTO sur cette machine (reculs de +0,05 à +5,2 %, consignés), et les lignes `md` et `ngp` mesurent le CPU principal (68000/TLCS-900H), pas le Z80 son : seul `neogeo` mesure un Z80 son. Le relevé ne prouve donc pas encore le coût des Z80 sonores Mega Drive et NGP (banc à écrire en Z3, corrigé dans « Performances »). Les interpréteurs mesurés diffèrent parfois de la table des conventions du 27 décembre (MSX 80,55/81,21 contre 80,12 ; NGP 297,94/268,64 contre 301,44 ; MD 273,22/275,52 contre 273,63), écarts de mesure ou de construction, sans référence modifiée.

### Z1 — chaîne complète SMS, deux banques au même PC

**Fixture et export réel.** `tests/cov_loop.py::sms_bank_fixture` génère une cartouche SMS synthétique de 48 Kio (trois banques de 16 Kio, aucun ROM ni corpus dans le dépôt). La banque 0 fait `DI ; LD SP,$DFF0 ; LD B,8 ; boucle : LD A,1 ; LD ($FFFE),A ; CALL $4000 ; LD ($C001),A ; LD A,2 ; LD ($FFFE),A ; CALL $4000 ; LD ($C002),A ; DJNZ boucle ; JR $`. La banque 1 place à `$4000` `LD A,$11 ; LD ($C000),A ; RET` ; la banque 2 y place `LD A,$22 ; INC A ; LD ($C000),A ; RET`. Huit tours donnent à chaque tête au moins huit hits, ce qui évite le repli interpréteur du mode précis décrit ci-dessous.

```bash
memscan/build/deepeel z80 explore sms <fixture> --attract-frames 0 --max-total 200000 \
  --max-steps 200 --no-vector-seeds --no-closure --no-sessions --no-solve --no-infer \
  --entry 0:0 --cov <cov>
memscan/build/bin/m0recomp <fixture> --system sms --target desktop --coverage <cov> \
  --meta-precise --output-prefix precise -o <projet>
```

L’export v1 réel contient les deux contextes de banque au même PC `@4000` : `01 4000 21 38 @4000` et `02 4000 21 40 @4000` (les compteurs de hits peuvent varier selon l’exploration ; le test exige `flags & 0x21 == 0x21` et les deux couples `(banque, offset)` `(1, 0x4000)` et `(2, 0x4000)`). Comme `sega_machine.c` n’a pas de `cov_context`, les lignes SMS n’ont pas de jeton `~` : la banque est portée par le champ `bank`/offset et le PC par `@` ; `m0recomp` place la ligne en `page << 16 | pc`. Le C généré par m0recomp contient les deux destinations `0x014000` (région `r_1`, `Z.a = 0x11`) et `0x024000` (région `r_2`, `Z.a = 0x22` puis `sg_inc`) dans `entry_pc`/`entry_fn`, et l’aiguillage `machine.page[pc >> 14]`. Les entrées générées sont `0x000000, 0x000006, 0x000008, 0x00000b, 0x00000e, 0x000011, 0x000013, 0x000016, 0x000019, 0x00001c, 0x00001e, 0x014000, 0x014002, 0x014005, 0x024000, 0x024002, 0x024003, 0x024006`.

**Trois exécutions.** Sorties brutes avec `--frames 2 --no-render --ram-rom-out` (octets `C000..C003` = `[0x23, 0x11, 0x23, 0x00]`, soit 35,17,35,0) :

| Exécution | Sortie brute | RAM `C000..C003` |
|---|---|---|
| interprété (`--interp`) | `frames=2 cycles=119476 pc=001e page=0,2,2 compiled=0 interpreted=9968 run_hash=74dcb885` | `[35, 17, 35, 0]` |
| précis (`--meta-precise`) | `frames=2 cycles=119476 pc=001e page=0,2,2 compiled=24 interpreted=0 run_hash=74dcb885` | `[35, 17, 35, 0]` |
| rapide (défaut) | `frames=2 cycles=119476 pc=001e page=0,2,2 compiled=32 interpreted=0 run_hash=74dcb885` | `[35, 17, 35, 0]` |

Les trois empreintes, cycles et RAM concordent ; `C001=0x11` vient de la banque 1 et `C002=0x23` de la banque 2, après commutation au même PC `$4000`. Le cas est ajouté à `tests/cov_loop.py` (`sms_bank_case`) et enregistré dans `tests/CMakeLists.txt` sous `cov_loop_sms_bank`. Commandes et résultats :

```bash
ctest --test-dir memscan/build -R '^cov_loop_sms_bank$' --output-on-failure
# 1/1 Passed 9.08 s (9.08 s avec -V)
ctest --test-dir memscan/build -R '^cov_loop_sms$' --output-on-failure
# 1/1 Passed 9.55 s (cas SMS historique inchangé)
```

**Écart observé hors test retenu (non bloquant, pas une divergence).** Une première fixture minimale à trois appels (`CALL` avec 6 hits, sous le seuil d’entrée de 8, après une écriture de mapper) donne en précis `compiled=4 interpreted=1 run_hash=6acf7ffa` : l’écriture `$FFFE` pose `machine.remapped`, `sg_event` fait sortir la région au `SYNC` suivant, et le `CALL` séquentiel non marqué entrée est exécuté par l’interpréteur une fois avant que le répartiteur retrouve la banque 2 correcte. Le résultat et l’empreinte restent identiques (`6acf7ffa`) à l’interpréteur et au rapide (`compiled=5 interpreted=0`) ; la fixture retenue à huit tours rend toutes les têtes entrées et supprime ce repli. À garder en tête pour les entrées de reprise après changement de banque (Z1bis/Z3bis).

**Prochaine action.** Z1bis : ajouter le filet CTest de référence CPU et le différentiel commun du code généré pour les sept cibles, en commençant par généraliser `test_neogeo_z80_random.py` sans le copier sept fois, puis en exerçant la couverture amincie et le retour des manques ; aucun échec ne doit être masqué par une référence.


## Journal Z1bis et Z2 — 28 décembre 2026

### Révisions, constructions et commandes

**Révisions.** deepeel `3ca0ab6b4693c2685f22a566aa35e0ca384490fb` et m0boy `0340de81` (`Z80 : filet de conformité et fidélité commune`, dans `../m0boy`). Aucun changement de code deepeel : seule cette documentation est mise à jour. Constructions m0boy avec Clang 23.1.1, `M0BOY_LTO=OFF`, `CMAKE_BUILD_TYPE=Release`, `BUILD_TESTS=ON`, sous `TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp`, `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`, `CMAKE_BUILD_PARALLEL_LEVEL=1`, après attente `pgrep -x cc1plus` + `pgrep -x cc1` < 2, et `systemd-run --user --scope -q --slice=claude.slice nice`. Les projets générés par les tests sont créés dans `m0boy/build/z80_diff_*` et `m0boy/build/z80_fidelity_*` (aucun corpus ni ROM dans le dépôt). Aucun `push`.

SHA-256 des binaires utilisés pour le relevé final : `build/bin/m0recomp` `7f441cf43f59700320a8579cfc2a919faf9b75e95bebcea9e02b5cc3e885569a` ; `build/bin/test_z80_corpus` `ec7119aa33741427be65a76c398a1d2ae50d2a590ad16653a5bbb3fc7c37905c` ; `build/bin/test_z80_execution` `acf45f589e7af7f570b81d34c6914002ae6890bd47ea94cc4d07c6cb8435b3ad` ; `build/bin/test_z80_fast` `491e6978a256bd9bf4e1d1b4f4f620cf412d03a92ff6bf78e041407e1baa7357`.

```bash
cd /run/media/m/Windows/nights/ds/zplan/m0boy
cmake --build build --parallel 1          # reconfigure après CMakeLists, puis « no work to do »
ctest --test-dir build -N -R '^z80_|^neogeo_z80_random$'
# 15 tests : neogeo_z80_random, z80_execution_reference, z80_fast_path_against_reference,
# z80_reference_corpus, z80_diff_{sg1000,sms,gg,msx,neogeo,megadrive,ngp},
# z80_fidelity_{sg1000,sms,gg,msx}
```

### Z1bis — référence CPU et différentiel des sept cibles

**Fichiers.** `tests/test_z80_corpus.cpp`, `tests/test_z80_reference.py`, `tests/z80_diff.py` et le wrapper `tests/test_neogeo_z80_random.py` ; CTests `z80_reference_corpus`, `z80_diff_<cible>` (graine 1, timeout 1800 s, travaux dans `build/z80_diff_<cible>`), `neogeo_z80_random` inchangé dans son nom. `test_z80_corpus` lit SingleStepTests JSON (un fichier ou un répertoire) et les `.com` CP/M via un harnais BDOS minimal ; variable `M0BOY_Z80_CORPUS` ou `Z80_CORPUS`, retour 77 et skip CTest sans corpus. Il vérifie les champs et la mémoire attendus pour l'interpréteur et le chemin rapide, et compare aussi l'état complet, la mémoire et les cycles entre `z80_step` et `z80_step_fast`.

**Limite corrigée dans le plan.** Le CTest de corpus ne compare que `z80_step` (interpréteur de référence) et `z80_step_fast` (chemin rapide) ; il ne passe ni le build généré précis ni le build généré rapide. Le code généré est couvert séparément par `z80_diff_<cible>`. Aucun corpus externe n'étant présent dans le dépôt, `z80_reference_corpus` est **Skipped** en CTest (`109: z80 reference corpus absent (M0BOY_Z80_CORPUS): skipped`). Le fichier ZEXALL `.sms` disponible hors dépôt n'est pas un `.com` et n'est pas accepté par le harnais actuel ; il n'a pas été testé. Validation du chemin de test sur deux corpus synthétiques temporaires (hors dépôt) :

```text
z80 vectors: 1 cases, 0 failure(s), interpreter and fast path
z80 reference vectors: 1 cases from 1 file(s) ok
z80 reference com: ok (OK)
```

**Différentiel partagé.** `z80_diff.py` génère un programme Z80 aléatoire à graine fixe (ALU, chargements/stockages, `CALL`/`RET`, sauts indirects, `CB`/`ED`/`DD`/`FD`, banques SMS/GG/MSX, code copié en RAM, interruptions selon la cible), construit un profil complet et un profil aminci, compare les empreintes d'état natives à `--interp`, puis exporte les manques via `M0_COVERAGE`, régénère et exige zéro manque. Les quatre Z80 principaux testent aussi le build précis (`--meta-precise`) contre le build rapide et l'interpréteur ; Neo Geo, Mega Drive et NGP comparent le build natif à l'interpréteur (pas de build précis dans ce script pour ces trois cibles), en plus de `test_z80_fast` pour le cœur rapide. `test_neogeo_z80_random.py` appelle le module partagé pour les graines 1 à 4 (sans retour de couverture) ; le CTest `z80_diff_neogeo` fait le retour de couverture à la graine 1.

**Résultats bruts (graine 1, CTest final).** Les sept CTests `z80_diff_*` passent. Manques exportés par le profil aminci (lignes non-commentaires des fichiers `miss1.cov`) et restes après régénération :

| Cible | Manques exportés | Reste après régénération |
|---|---:|---:|
| SG-1000 | 46 | 0 |
| Master System | 50 | 0 |
| Game Gear | 47 | 0 |
| MSX | 50 | 0 |
| Neo Geo | 12 (Z80) | 0 |
| Mega Drive | 14 (Z80 ; 18 lignes au total dont 4 lignes 68000) | 0 Z80 (4 lignes 68000 restent hors filtre) |
| NGP | 13 (Z80 ; 1828 lignes au total dont 1815 TLCS-900H) | 0 Z80 (1815 lignes TLCS restent hors filtre) |

**Limites constatées (non masquées).** Le différentiel est synthétique et à une graine en CTest. Sur SG-1000, SMS, GG et MSX, le code copié en RAM (`$C000+`) reste exécuté par l'interpréteur (manque déjà relevé, Z3bis) ; sur Neo Geo, le code RAM au-delà de `$F800` est refusé par `NeoPlatform::fits` et reste interprété. Les programmes amincis/`strict` de Mega Drive et NGP évitent l'I/O et les interruptions (et Neo Geo strict évite tout sauf les instructions traduisibles) ; le test plein conserve ces fonctions. `test_z80_execution` affiche `Z80 arithmetic, prefixes, timing, interrupts and bus: ok` et `test_z80_fast` affiche `z80_fast: 39328 cases compared, 42592 declined, 0 failure(s)` ; les 42 592 cas déclinés ne comptent pas comme validés sur le chemin rapide.

### Z2 — fidélité commune SG-1000, SMS, GG et MSX

**Fixture.** `tests/z80_fidelity.py` construit une cartouche synthétique par cible et sa couverture complète dans `build/z80_fidelity_<cible>/`, puis compare `--interp`, le build généré précis (`--meta-precise`) et le build généré rapide aux échéances de trames 1 à 5 : sortie complète (`run_hash`, cycles, PC, compteurs, `out_mismatch`), RAM exportée (`--ram-out` pour SG-1000 et MSX ; `--ram-rom-out` pour SMS et GG ; option `--ram-out` ajoutée à `targets/sg1000/host/sg_host.c`) et WAV. La sortie SG-1000 est aussi contrôlée à `out_mismatch=0`. Cas communs : EI différé avec IRQ en attente (le `LD A,($C180)` après EI lit `$11` avant que l'ISR n'écrive `$22` ; journal `A1`, IRQ, `A2`), HALT et réveil sur IRQ avec écritures PSG/AY avant/après (SN76489 période + volume plein puis volume 0 `$9F` ; AY volume canal A `$0F` puis `$00`), préfixes `DD`/`FD`-`CB` (`SET 0,(IY+3)`, `RES 4,(IX+3)`, `RLC (IY+3)` ; `$C123=$4A`, `$C124=$02`), `LDIR` interrompu avec drapeau de répétition (IRQ VBlank `$83` entre `C0` et `C1`, copie `$C200..$C2FF` conforme au motif), pile de retour modifiée (`EX (SP),HL` saute le marqueur `$EE` et journalise `$30`). Cas décisifs : SMS banques 1/2 par `$FFFE` appelées à `$4000` (`$C110=$11`, `$C111=$22`) et IRQ de ligne (reg 0 `$36`, reg 10 `50`, journal `D0 80 D1`) ; GG changement de page `$FFFE`/`$FFFF`, lecture du premier octet `$3E` de la banque 2 en `$8000`, Start à la trame 2 (journal `$50`), registre stéréo `$06` (`$F0` puis `$00`, relecture `$C130=0`) ; MSX deux banques ASCII16 au même PC `$8010` (`$7000`, retours `$A1/$B2/$A1` en `$C140..$C142`), appels BIOS `ENASLT` (`$0024`) et `RSLREG` (`$0138`) avant/après commutation (`$C114==$C115`), retour BIOS/cartouche et hook H.TIMI. Le WAV est aussi vérifié : son non nul avant HALT et silence (octets `0x80`) sur les 400 derniers échantillons après le réveil. Correction de fixture en cours de route : le couple PSG post-réveil `0x80,0x0F` ne coupait pas le son (il réécrivait la période) ; remplacé par `0x9F` (volume canal 0 coupé), et les adresses de travail ont été déplacées pour ne pas recouvrir la destination `LDIR`.

**Écart relevé et limite du mode rapide (non masqué).** Le premier jet échouait en rapide à la trame 3 : `run_hash` différent alors que PC, cycles, journal, WAV et, après nettoyage de la pile résiduelle, RAM étaient identiques. Deux causes distinctes : (1) l'échéance tombait dans la boucle `LDIR` (`pc=01dd`, `interp run_hash=0a13082f` contre `fast run_hash=39046ad9`, RAM différente en `$C3EC` par résidu de pile) ; la fixture a été raccourcie (compteur de passes `$C0F4`, un seul `LDIR`) pour que les trames 1 à 5 tombent dans la boucle d'attente, et la pile résiduelle sous SP est remise à zéro avant l'inactivité ; (2) même dans l'inactivité (`pc=020d` sur SG-1000, `pc=4177` sur MSX), le mode rapide ne calcule que les drapeaux vivants : `XOR A` suivi de `JR Z` émet `Z.f = z80_sz(Z.a)` au lieu de `z80_szp(Z.a)`, donc le bit PV de F diffère de l'interpréteur à l'échéance (`sg1000 f3` : `c8f3b458` contre `4716f3f4` ; `msx f3` : `13015edb` contre `f4036667` lors des essais intermédiaires). La fixture matérialise donc F avant l'inactivité par `XOR A; PUSH AF; POP AF` (`PUSH AF` rend tous les drapeaux vivants pour l'analyse) ; c'est un alignement du point d'observation, pas un correctif du chemin rapide. Le mode rapide peut toujours différer de `run_hash` interpréteur quand des drapeaux morts restent partiels ; aucune référence n'a été modifiée et ce comportement est consigné ici (pas de capture externe à passer à `deepeel desync`, la divergence est interne entre chemins d'exécution du même code généré).

**Résultats bruts (CTest final).**

```text
sg1000: ok; events 12: a181a2b0208121c083c130f0; states equal at frames (1, 2, 3, 4, 5)
sms:    ok; events 18: a181a2404142b0208121c083c130d080d1f0; states equal at frames (1, 2, 3, 4, 5)
gg:     ok; events 18: a181a240414260b020812161c08350c130f0; states equal at frames (1, 2, 3, 4, 5)
msx:    ok; events 18: a181a23f4041424344b0208121c083c130f0; states equal at frames (1, 2, 3, 4, 5)
```

### Vérification finale et prochaine action

```bash
cd /run/media/m/Windows/nights/ds/zplan/m0boy
TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  systemd-run --user --scope -q --slice=claude.slice nice \
  ctest --test-dir build -R '^z80_|^neogeo_z80_random$' --output-on-failure
# 100% tests passed out of 15 ; 1 Skipped (z80_reference_corpus) ; Total Test time (real) = 354.99 s
# neogeo_z80_random 62.59 s, z80_execution_reference 0.01 s, z80_fast_path_against_reference 10.56 s,
# z80_diff_sg1000 22.73 s, sms 25.31 s, gg 26.25 s, msx 26.93 s, neogeo 46.43 s, megadrive 51.15 s, ngp 29.41 s,
# z80_fidelity_sg1000 11.82 s, sms 13.85 s, gg 13.87 s, msx 14.04 s.
```

Aucune mesure de performance ni de coût CPU n'a été refaite en Z1bis/Z2 (travail de tests et d'observabilité du harnais ; le changement `sg_host.c` n'ajoute qu'une option d'export). Aucun corpus externe, ROM ou BIOS n'a été ajouté au dépôt ; aucun `push`.

**Prochaine action — Z2bis**, conformément à l'ordre du plan : traiter MEMPTR/WZ, les cas non documentés (`SCF`/`CCF` avec Q, `PV` de `LD A,I`/`LD A,R` interrompu, drapeaux des répétitions de blocs interrompues), les modes d'interruption (IM 0/IM 2, NMI pendant HALT/juste après EI/répétition), le temps du bus MSX et le temps du bus Mega Drive, en commençant par un test par point et en vérifiant les trois chemins (interpréteur, précis, rapide) ; les manques de code RAM des quatre Z80 principaux et de la Neo Geo restent pour Z3bis.

## Journal Z2bis — 28 décembre 2026

### Révisions, construction et vérification

**Révisions.** deepeel `3ca0ab6b` inchangé (documentation seulement) et m0boy `13bfa3be` (`SG-1000 golden : référence mise à jour après Z2bis`) dans `../m0boy`. Les changements Z2bis vont de `8ab12f58` (WZ) à `13bfa3be` (référence golden) ; le commit `f3c438b2` est le dernier antérieur. Aucun `push`. Aucune ROM, BIOS, couverture de jeu ni corpus externe ajouté au dépôt.

Constructions et tests avec `TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp`, `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`, `CMAKE_BUILD_PARALLEL_LEVEL=1`, `-j1`, après attente `pgrep -x cc1plus` + `pgrep -x cc1` < 2, sous `systemd-run --user --scope -q --slice=claude.slice nice`. m0boy utilise Clang 23.1.1, `M0BOY_LTO=OFF`, `CMAKE_BUILD_TYPE=Release`, `BUILD_TESTS=ON` ; deepeel utilise GCC 16.2.1, `DP_LTO=OFF`.

```bash
cd /run/media/m/Windows/nights/ds/zplan/m0boy
TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  CMAKE_BUILD_PARALLEL_LEVEL=1 \
  systemd-run --user --scope -q --slice=claude.slice nice \
  ctest --test-dir build -R '^(neogeo_z80_random|z80_.*|megadrive_full_bus|sg1000_generated_sources_reference)$' \
  --output-on-failure
```

Résultat brut : **100 % des tests passent sur 19**, `112 - z80_reference_corpus (Skipped)`, durée totale 639,51 s. Détail des durées : `neogeo_z80_random` 72,25 s ; `z80_execution_reference` 0,01 s ; `z80_fast_path_against_reference` 10,72 s ; `z80_msx_wait` 0,01 s ; `z80_reference_corpus` ignoré 0,04 s ; `z80_diff_sg1000` 30,07 s, `z80_diff_sms` 43,33 s, `z80_diff_gg` 43,14 s, `z80_diff_msx` 55,19 s, `z80_diff_neogeo` 55,40 s, `z80_diff_megadrive` 73,03 s, `z80_diff_ngp` 34,99 s ; `z80_fidelity_sg1000` 26,14 s, `z80_fidelity_sms` 23,90 s, `z80_fidelity_gg` 25,54 s, `z80_fidelity_msx` 18,61 s ; `z80_interrupt_modes` 126,75 s ; `sg1000_generated_sources_reference` 0,38 s ; `megadrive_full_bus` 0,02 s. `test_z80_execution` affiche `Z80 arithmetic, prefixes, timing, interrupts, bus, MEMPTR, Q, LD A,I/R, blocks and IM0: ok` ; `test_z80_fast` affiche `z80_fast: 39326 cases compared, 42594 declined, 0 failure(s)` (les 42 594 cas déclinés ne comptent pas comme validés sur le chemin rapide). Les manques amincis relevés par `z80_diff.py` restent : SG-1000 46, SMS 50, GG 47, MSX 50, Neo Geo 12, Mega Drive 14, NGP 13 ; restes 0 pour chaque Z80 après régénération.

```bash
cd /run/media/m/Windows/nights/ds/zplan/memscan
TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  CMAKE_BUILD_PARALLEL_LEVEL=1 systemd-run --user --scope -q --slice=claude.slice nice \
  ninja -j1 -C build deepeel test_z80 test_z80_stores test_msx test_msx_bios \
  msx_bios_reference msx_bios_instrumented
TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  CMAKE_BUILD_PARALLEL_LEVEL=1 systemd-run --user --scope -q --slice=claude.slice nice \
  ctest --test-dir build -R 'z80|msx|sms' -E 'bench|cov_loop' --output-on-failure
```

Résultat brut deepeel : **20/20 tests passent** (`core_spool_fair_z80`, `z80`, `msx`, `z80_stores`, `msx_bios`, `msx_bios_equivalence`, `rtcode_sms_source`, `core_cli_msx`, `core_cells_auto_z80`, `core_closure_z80`, `core_closure_reg_z80`, `core_campaign_z80`, `z80_cov_geom`, `core_closure_ixtable_z80`, `core_closure_stackret_z80`, `core_closure_portout_msx`, `core_closure_seedcap_z80`, `core_closure_truth_z80`, `core_map_z80`, `msx_regs_parity`). Les tests deepeel ne révèlent aucune divergence après le changement du temps MSX.

### Travail Z2bis et corrections du plan

| Commit m0boy | Changement | Tests et portée |
|---|---|---|
| `8ab12f58` | MEMPTR/WZ dans `z80_t`, cœur `z80_ops.h`, chemin rapide et traducteur ; WZ émis seulement si le scan ROM voit `BIT n,(HL)` ; `z80_fidelity.py` étendu | `test_z80_execution`, `test_z80_fast`, `z80_fidelity` ; `offsetof(z80_t,user)` reste 48 |
| `51b6b2f9` | registre Q pour `SCF`/`CCF` dans interpréteur, chemin rapide et traducteur ; émission conditionnée par la présence de `SCF`/`CCF` | tests cœur et fidélité |
| `c2a64794` | `P/V` de `LD A,I` et `LD A,R` effacé par une interruption acceptée (`LI`) dans les trois chemins | test cœur et fidélité |
| `7b009d73` | drapeaux des répétitions de blocs interrompues (`LDIR`, `CPIR`, `INIR`, `OTIR`) dans l’interpréteur et le traducteur | `test_z80_execution` |
| `1a3fcdb8` | attente M1 MSX : un état d’attente par cycle M1 (deux pour CB/ED/DD/FD) via `Z80_MSX_WAIT` et `Platform::m1_wait()` ; HALT et interruptions ajustés ; `test_z80_msx_wait` et CTest `z80_msx_wait` | contrat vérifié : NOP 5 T, LD A,n 8 T, BIT 0,A 10 T, LD A,I 11 T, LD IX,nn 16 T, BIT 0,(IX+1) 22 T, SRL (IX+1) 25 T ; fixture de fidélité MSX raccourcie (délai 1500, 16 boucles) |
| `8788025d` | attente d’accès Z80 au bus 68000/VDP Mega Drive : 3 T-states par accès à `$8000-$FFFF` ou `$7F00-$7FFF`, macro `MD_Z80_BUS_WAIT` (moyenne documentée matériel 2–5) ; `test_megadrive_full_bus` | effet sur le 68000 **non modélisé** : les deux horloges ne se rejoignent qu’aux frontières de rattrapage |
| `19e5ed17` | `tests/z80_interrupts.py` et CTest `z80_interrupt_modes` : six scénarios (HALT, répétition, EI, `LD A,I`, `LD A,R`, bloc) ; IM 0 général exécute l’opcode fourni par le bus via `z80_im0`, NMI pris avant l’instruction suivant EI par `SYNC`, `LI` effacé à l’acceptation IRQ | 6/6 scénarios, 126,75 s |
| `2aeb9d4a` | hash d’état Neo Geo : WZ/Q/LI normalisés sur la copie hachée uniquement ; `ng_save`/`ng_load` conservent les octets réels | `test_neogeo_z80_random.py`, graines 1–4 |
| `13bfa3be` | référence golden SG-1000 mise à jour après changements des en-têtes Z80 copiés et du traducteur | `sg1000_generated_sources_reference` passe ; aucun écart de comportement masqué, les tests Z80 et fidélité sont verts |

**Corrections du plan.**

- **ZEXALL.** L’affirmation « `BIT n,(HL)` a des bits X/Y faux (66 tests ZEXALL sur 67) » n’a pas été vérifiée dans cette passe : aucun corpus externe n’est dans le dépôt et le fichier ZEXALL `.sms` hors dépôt n’est pas accepté par le harnais `.com`. Le CTest `z80_reference_corpus` reste **Skipped** (77) ; les tests synthétiques valident WZ, Q et LI, sans prétendre reproduire le décompte ZEXALL.
- **Différentiel sur d’autres graines (30 décembre).** `z80_diff.py`, graines 2 à 5 selon la cible (SG-1000, SMS, GG, MSX). MSX graine 3 : le mode rapide différait de l’interpréteur par deux octets sous le pointeur de pile ; avec `--meta-sync-cycles 1` il est identique, c’est donc le retard d’interruption voulu (têtes de boucle) et non un défaut de traduction. Le différentiel refait désormais ce contrôle au lieu d’échouer. SG-1000 graine 3 : le programme aléatoire écrasait sa pile (1 Kio de RAM replié) ; ses données sont désormais sous la pile. Le retard maximal par cible reste à mesurer.
- **Latence d’interruption du mode rapide.** Toujours non mesurée par cible ; le plan laisse la borne `sync_cycles` à établir en Z6/Z3, sans la déclarer acquise.
- **Mega Drive.** Le temps de bus ajouté est une moyenne déterministe de 3 T-states par accès ; la pénalité subie par le 68000 et la granularité exacte des accès ne sont pas simulées, et ce point reste une limite explicite.
- **MSX.** L’attente M1 est bien un état par cycle M1 et deux pour les préfixes ; les tests deepeel et le contrat `test_z80_msx_wait` concordent. La construction de référence golden SG-1000 a été mise à jour avec justification dans le commit `13bfa3be`.
- **Neo Geo.** La normalisation du hash ne masque pas une divergence de comportement : elle exclut seulement WZ/Q/LI internes que le runtime ne maintient pas dans le hachage ; sauvegarde et chargement conservent les valeurs réelles.

**Limites restantes avant Z3bis.** Code RAM non encore compilé sur SG-1000, SMS, GG, MSX et Neo Geo ; miroir Mega Drive `$2000–$3FFF` et fenêtre `$8000–$FFFF` non traités par `emit_ram_code` ; opérandes automodifiés et plafond de 16 pages sans compteurs d’omission ; corpus externe absent ; latence d’interruption du mode rapide non mesurée ; effet 68000 des accès Z80 Mega Drive non modélisé.

**Prochaine action — Z3bis**, conformément à l’ordre du plan : brancher `emit_ram_code` sur les Sega 8 bits, MSX et Neo Geo, ajouter le miroir Mega Drive, lire les opérandes patchés à l’exécution et publier les compteurs d’omission, avec un test de couverture amincie → manques RAM exportés → régénération sans manque.

## Journal Z3bis — 28 décembre 2026

### Révisions et implémentation

**Révisions.** deepeel `3ca0ab6b` inchangé (documentation seulement) et m0boy `8b8d19979935900ca4b24eed000676c029c4aee6` dans `/run/media/m/Windows/nights/ds/zplan/m0boy` (`Z80 : code RAM partagé, miroir Mega Drive et opérandes patchés`). Aucun `push`. Aucune ROM, BIOS, couverture de jeu ni corpus externe ajouté.

- **`ram_code.cpp` / `translate.cpp`.** `RamLayout { base, size, phys_size }` décrit la fenêtre invitée et la RAM physique (miroir par `Z80_RAM_MAP`). `emit_ram_code` émet les accès par `RD`/`WR`, les gardes par `z80_ram_guard` (blocs coupés aux frontières de miroir), un préfixe de régions `zram_r_` pour cohabiter avec `r_` dans `sg_gen.c`, et le mode `m1_wait` MSX. Un opcode vu avec au moins trois variantes au même octet de tête (`Flow::Dynamic`) n'est plus exclu : la garde ne porte que sur le premier octet et `sg_ram_op(pc)` décode et exécute les octets vivants. Les compteurs `ram_patched`, `ram_variant_omissions` et `ram_page_omissions` sont publiés par la sortie de `m0recomp` (`z80 RAM: ...; patched N, omitted variants N, omitted pages N` et `Z80-RAM=...` pour Neo Geo).
- **Sega 8 bits et MSX.** `sg_z80_ram.h` sert SG-1000, SMS, GG et MSX ; `sg_z80_ram.c` est généré dans chaque projet et appelé par `sg1000.c`/`gg.c` avant l'interpréteur. Les runtimes exportent les instructions RAM interprétées en v1 (`m0_cov_add_z80_v1`, jetons `@`/`~`), avec contrôle de slot MSX et arrêt sur écriture de code ou bascule PPI A8. La fenêtre logique est `C000-FFFF` (physique 1 Kio SG-1000, 8 Kio SMS/GG) ou les `msx_ram` octets du haut pour MSX. L'ancien `--ram-image` (instantané divergent) est retiré du CLI, du générateur, de l'émetteur et de la documentation.
- **Neo Geo.** `neogeo.c` exporte les instructions de la RAM son `F800-FFFF` en v1 et appelle `z80_ram_run` avant l'interpréteur ; le générateur lit ces lignes et écrit `native/sound_ram.c` avec `neogeo_z80_ram.h`.
- **Mega Drive.** `md_z80_ram.h` déclare la fenêtre logique `0000-3FFF` pour 8 Kio physiques (miroir `2000-3FFF`) ; le générateur duplique les instructions observées sur les deux alias, et `md_full_audio.c` accepte, note et exporte les PC jusqu'à `3FFF` avec index physique `pc & 1FFF`.
- **NGP.** Le chemin existant `ngp_z80_gen.c` profite du nouvel en-tête `z80_ram.h` (mêmes garanties de miroir/logique) sans changement de format ; les tests NGP restent verts.
- **Tests ajoutés/étendus.** `tests/z80_diff.py` inclut les lignes RAM v1 dans les couvertures, exécute réellement la routine copiée en RAM sur les Sega/MSX/Neo Geo/MD/NGP, exige un rapport `z80 RAM` ou `Z80-RAM` non nul et vérifie le retour couverture (manques RAM exportés puis zéro reste). `tests/z80_ram_code.py` (CTest `z80_ram_code`) vérifie les opérandes patchés SG-1000 (quatre variantes, rapport `z80 RAM: 1 compiled in 1 regions; patched 1, omitted variants 3, omitted pages 0`, RAM `11 22 33 44`) et le miroir Mega Drive (`JP 2800` vers les octets chargés en `0800`, cas `0x2800` et `0x0800` dans `md_full_z80.c`, aucune ligne Z80 manquante en `M0_COVERAGE`).

### Commandes et résultats bruts

Construction m0boy sous `TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp`, `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`, `CMAKE_BUILD_PARALLEL_LEVEL=1`, `-j1`, après attente `pgrep -x cc1plus` + `pgrep -x cc1` < 2, sous `systemd-run --user --scope -q --slice=claude.slice nice`.

```bash
cd /run/media/m/Windows/nights/ds/zplan/m0boy
TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  CMAKE_BUILD_PARALLEL_LEVEL=1 systemd-run --user --scope -q --slice=claude.slice nice \
  ctest --test-dir build -R '^(neogeo_z80_random|z80_.*|megadrive_full_bus|sg1000_generated_sources_reference)$' \
  --output-on-failure
```

Résultat final : **100 % des tests passent sur 20**, `112 - z80_reference_corpus (Skipped)`, durée totale 782,60 s. Durées : `neogeo_z80_random` 218,35 s (graines 1–4 `ok`), `z80_execution_reference` 0,00 s, `z80_fast_path_against_reference` 10,58 s, `z80_msx_wait` 0,00 s, `z80_reference_corpus` ignoré 0,03 s, `z80_diff_sg1000` 57,18 s, `z80_diff_sms` 40,05 s, `z80_diff_gg` 39,65 s, `z80_diff_msx` 45,49 s, `z80_diff_neogeo` 51,54 s, `z80_diff_megadrive` 59,00 s, `z80_diff_ngp` 34,00 s, `z80_fidelity_sg1000` 18,22 s, `z80_fidelity_sms` 20,99 s, `z80_fidelity_gg` 20,99 s, `z80_fidelity_msx` 21,47 s, `z80_interrupt_modes` 104,69 s, `z80_ram_code` 40,12 s, `sg1000_generated_sources_reference` 0,22 s, `megadrive_full_bus` 0,00 s.

Sorties brutes des binaires : `Z80 arithmetic, prefixes, timing, interrupts, bus, MEMPTR, Q, LD A,I/R, blocks and IM0: ok` ; `z80_fast: 39326 cases compared, 42594 declined, 0 failure(s)` ; `z80 MSX M1 waits: ok` ; `megadrive_full_bus: 0 failure(s)` ; `z80 ram code: patched operands and Mega Drive mirror ok` ; `sg1000 generated sources match the reference`.

Manques amincis et restes après régénération : SG-1000 49/0, SMS 52/0, GG 47/0, MSX 52/0, Neo Geo 14/0, Mega Drive 10/0, NGP 17/0. Les compteurs augmentent par rapport à Z2bis parce que les routines RAM copiées sont désormais couvertes et exportées ; tous les restes sont nuls.

Référence golden SG-1000 mise à jour dans `tests/golden/sg1000_synthetic.sha256` : nouveaux SHA-256 `desktop-precise 2d9cb6a2...`, `desktop-default bbbfb441...`, `meta-precise 8b690bde...`, `meta-default 188af129...`, `pokitto-precise 55fc3a6b...`, `pokitto-default 186c2288...`. Justification : les sources générées gagnent `sg_z80_ram.c`, `sg_z80_ram.h`, les macros `SG_Z80_RAM_*` et le dispatch/export RAM de `sg1000.c` ; aucun écart de comportement n'est masqué, les tests Z80, différentiels et fidélité sont verts.

```bash
cd /run/media/m/Windows/nights/ds/zplan/memscan
TMPDIR=/run/media/m/Windows/nights/ds/zplan/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy \
  CMAKE_BUILD_PARALLEL_LEVEL=1 systemd-run --user --scope -q --slice=claude.slice nice \
  ctest --test-dir build -R 'z80|msx|sms' -E 'bench|cov_loop' --output-on-failure
```

Résultat deepeel final : **20/20 tests passent**, 20,08 s ; aucune régression après Z3bis. Aucun corpus externe, aucune ROM ou BIOS utilisé ; `deepeel desync` n'a pas été nécessaire (toutes les comparaisons natives/interpréteur sont identiques et aucune divergence n'est apparue). Aucune mesure de performance ou de coût CPU n'a été refaite en Z2bis/Z3bis.

### Limites restantes et prochaine action

- Le code RAM Sega/MSX/Neo Geo est émis en mode précis (synchronisation à chaque instruction, drapeaux complets), pas avec l'analyse de drapeaux du mode rapide ; aucun coût CPU n'est mesuré.
- Les opérandes patchés passent par `sg_ram_op` (décodage/exécution par le cœur) et non par une instruction native abaissée ; le préfixe de garde est le premier octet. Le plafond de 16 pages est compté couverture vide et saturation vérifiées sur le traducteur par `z80_ram_code_limits` (30 décembre : vingt instructions différentes à une même adresse, quatre omises et comptées). La saturation n’est pas rejouée dans une machine entière.
- La fenêtre Mega Drive `$8000-$FFFF` (fenêtre 68000 banquée) reste interprétée ; seul le miroir `$2000-$3FFF` est compilé. L'effet des accès Z80 sur le 68000 reste non modélisé.
- Les bascules de slot MSX par le BIOS simulé ou hors PPI A8 ne sont pas couvertes par un test dédié ; aucune latence d'interruption du mode rapide n'est mesurée.
- Corpus externes ZEXALL/SingleStepTests absents (CTest `z80_reference_corpus` ignoré 77), pas de validation sur ROM réelle.

Suite prévue alors (Z3, faite depuis) : commencer par Mega Drive puis NGP et Neo Geo (région exécutée, invalidation, repli, retraduction, banque Neo Geo, commandes/IRQ/NMI/audio, couverture vide, saturation des pages), sans commencer Z4/Z5/Z6.

## Journal Z3 — 29 décembre 2026

Nouveau CTest m0boy `z80_sound` (`tests/z80_sound.py`, cartouches synthétiques) pour les Z80 de son Mega Drive, NGP et
Neo Geo. Chaque cas : projet sans couverture (tout interprété et signalé), puis recompilé avec ce qui a été signalé ;
empreintes égales à `--interp` les deux fois.

| Cas | Résultat |
|---|---|
| pilote réécrit en RAM (A, B, A) | chaque version a sa page, aucun manque restant |
| vingt versions au même PC (limite 16) | les surplus restent interprétés et sont comptés |
| commandes du processeur principal, NMI, réponses (Neo Geo, NGP) | égales ; restent interprétés `IN`/`OUT` et `RETN` (Neo Geo), `RETN` (NGP) |
| deux bancs M-ROM au même PC (Neo Geo) | les deux bancs compilés ; restent les trois `IN` de changement de banc |

Deux défauts corrigés : le générateur NGP ne signalait pas les pages écartées ; les exports de couverture Z80 (SG-1000,
Game Gear, Mega Drive, NGP) notaient « interprétée » l’instruction interrompue quand le pas prenait une interruption
(`z80_takes_interrupt`, référence des sources SG-1000 mise à jour). Passent aussi `z80_diff` sur les sept cibles,
`z80_ram_code` et `test_ngp_e2e`. L’IRQ et l’audio sont comparés par `z80_diff`. Aucune mesure sur ROM réelle. Non
traité : le code TLCS-900H ajouté par le cas « commandes » du NGP reste en partie interprété après recompilation (hors
Z80, à examiner avec le plan NGP).

## Journal Z4, premier relevé — 29 décembre 2026

Sonic the Hedgehog (Game Gear, image locale hors dépôt), 1 800 trames d’attraction, couverture relevée par une
première construction. Construction `--meta-precise` : aucune instruction interprétée, empreintes égales à
l’interpréteur (1 à 3 600 trames), 977 k → 339 k instructions hôte par trame. Profil : composition du fond et VDP
environ 45 %, une région 27 % : attente `BIT 0,(IY+0)` / `JR Z` sur un drapeau posé par l’interruption, non reconnue.
Le mode rapide (défaut) diverge de l’interpréteur sur ce jeu, ce qui est prévu (interruptions servies aux têtes de
boucle), son retard maximal restant à mesurer.

Fait : `poll_skip` reconnaît `BIT n,(HL)` ou `(IX/IY+d)` puis `JR`/`JP` `Z`/`NZ` sur elle-même, avec garde à
l’exécution (octet en RAM et encore conforme au drapeau). Sonic GG : 611 M → 514 M instructions hôte (−15,8 %),
empreintes inchangées. CTest m0boy `z80_flag_wait`. Restent pour Z4 : SG-1000, SMS et MSX sur jeux réels, appels
indirects, opérations génériques les plus exécutées.

**Suite le même jour.** Ristar (Game Gear) attend sur `CP (HL)` puis `JR Z` : la reconnaissance couvre aussi
`CP (HL)` et `CP (IX/IY+d)`. Ristar : 716 M → 573 M instructions hôte sur 1 800 trames (−20 %), empreintes égales.
Il y reste 1 833 instructions interprétées (0,02 %) en `$03FF`–`$0408` : une instruction à cheval sur la frontière
entre le premier kilo-octet fixe et la page commutable (cause probable, non démontrée). Bomb Jack (SG-1000) : rien
d’interprété, empreintes égales, coût dominé par le filtre vidéo de l’hôte PC (environ 80 %).

## Journal Z5, première campagne — 29 décembre 2026

Neuf jeux locaux (hors dépôt), attraction sans entrée, 1 800 trames ; couverture relevée par une construction sans
couverture, puis projet `--meta-precise` (gcc `Release`). Les neuf sont égaux à `--interp` à 60 et 1 800 trames.
Instructions x86-64 par trame ; parts par `perf` d’après les noms de fonctions (approximatives). `compiled` et
`interpreted` sont les compteurs dynamiques de l’hôte, pas un recensement statique.

| Jeu | `compiled` | `interpreted` | Natif / trame | Interprété / trame | Image et son | Code traduit |
|---|---:|---:|---:|---:|---:|---:|
| SMS Alex Kidd | 46 428 | 1 | 874 k | 1 324 k | 76 % | 21 % |
| SMS Phantasy Star | 23 243 | 5 381 | 664 k | 1 160 k | 92 % | 5 % |
| SMS R-Type | 29 683 | 0 | 802 k | 1 402 k | 77 % | 17 % |
| SG Bomb Jack | 2 852 | 0 | 1 514 k | 1 859 k | 85 % | 12 % |
| SG Flicky | 5 711 | 2 942 | 1 683 k | 2 041 k | 83 % | 14 % |
| SG Girl’s Garden | 965 | 946 | 1 617 k | 1 871 k | 90 % | 8 % |
| GG Sonic | 24 011 | 0 | 286 k | 977 k | 67 % | 23 % |
| GG Ristar | 143 577 | 1 833 | 318 k | 869 k | 50 % | 38 % |
| GG Columns | 49 245 | 0 | 296 k | 780 k | 71 % | 17 % |

Constat : en mode précis, l’image et le son de l’hôte PC dominent (50 à 92 %) ; le gain restant du processeur seul est
borné à 5–38 %, et Z6 devra d’abord traiter la composition vidéo.

Replis : Ristar, frontière `$03FF` (cause probable, non démontrée) ; Phantasy Star, deux `JR NZ` vers l’instruction
suivante (`$8486`, `$87B8`, banque `$0C`), que le traducteur rejetait : **corrigé** (test m0boy `z80_branch_next`),
5 381 → 0 instruction interprétée, empreinte inchangée ; Flicky et Girl’s Garden, aucune adresse de ROM manquante,
donc code hors ROM (RAM), non réinjecté. **Restent pour Z5** : MSX (aucune image locale relevée), attentes par jeu,
opérations génériques, entrées jouées.

## Correction de la campagne Z5 — 30 décembre 2026

Flicky et Girl’s Garden rejoués : les instructions interprétées ne viennent pas de code en RAM (aucune ligne RAM
relevée, images et son égaux à `--interp` à 1 800 trames). Ce sont les instructions dans l’ombre d’un `EI`, que le
code généré confie exprès à l’interpréteur : Flicky `$0D5E` (`DJNZ` après `EI`, 2 810 fois), `$038E` et `$0395` ;
Girl’s Garden `$00E9` (`HALT` après `EI`, 946 fois). Environ 1,6 instruction par trame au plus : rien à traduire.

Dépassé le 31 décembre pour le code en RAM (m0boy e0f5960b) : `EI` y est traduit ; la boucle native s'arrête dès que
`EI` rend une interruption due ou que son délai court encore, et l'instruction que `EI` n'intègre pas (un `CALL`)
passe par le décodeur commun. Un second `EI` reste confié à l'interpréteur.

**30 décembre 2026 — deux modes.** SG-1000, SMS, Game Gear et MSX génèrent désormais le mode précis par défaut (`--meta-precise` reste accepté) ; `--port` reste le mode rapide, l’intermédiaire n’est plus produit sans option. Vérifié : `z80_fidelity_sms`. Les autres cibles du groupe n’ont pas été relancées.

## Portage : blocage des attentes (30 décembre 2026)

Deux causes figeaient le temps dans le portage (MSX, m0boy 4991eb89) :

- une boucle d'attente longue qui écrit un registre (état de commande VDP) n'était pas reconnue : toute boucle
  arrière d'au plus 64 instructions, sans écriture mémoire, qui lit un port attend désormais l'évènement suivant au
  bout de 64 tours ;
- une attente avec une interruption déjà due (`next_evt == cyc`) ne la prenait jamais (Gradius, `JP $`, trame 6).

Essai sur 1800 trames : Gradius affiche la même intro qu'en interprété et se joue ; Aleste (ROM MSX2 sur machine
MSX1) reste dans son attente dans les deux modes. Tests `*_port_end_to_end` Z80 : 4/4.

## Portage : attentes à travers un appel et temporisations (31 décembre 2026)

Deux défauts relevés en rejouant des cartouches SG-1000 et SMS en portage, sur 1800 trames avec leur propre
couverture :

- une boucle d'attente qui **appelle une routine** avant de relire son compteur n'était pas reconnue : le temps
  n'avançait plus (Championship Lode Runner, blocage vers la trame 1150). Le filet des boucles courtes traverse
  désormais les appels ;
- une boucle qui ne touche **que des registres** est une temporisation. Elle était traitée comme une attente (un
  évènement tous les 1024 tours, soit 14 trames au lieu de 6 sur Flicky). Son temps avance maintenant de sa durée
  (`sg_gen_port_delay`).

Après correction, les 14 cartouches de l'essai se terminent. Les images à la trame 1800 diffèrent de
l'interpréteur là où le jeu a pris de l'avance, ce qui est attendu sans comptage de cycles.

**Limite.** Un écran dont la durée vient seulement du temps de calcul, sans attente ni temporisation, passe
instantanément en portage (écran titre de Flicky, fait d'écritures VRAM). Le mode fidèle le montre.

Coût relevé : le rendu domine (80 % et plus sur Lode Runner et Aladdin). Le repli d'Aladdin vient des `OUTI`
déroulés en RAM, déjà traités à part (moins de 2 % du temps).

**Clôture Z4/Z5 (31 décembre).** MSX : deux cartouches locales, sans blocage en portage (Gradius 2 identique à
`--interp` à la trame 1800 ; Aleste, ROM MSX2 sur machine MSX1, invalide dans les deux modes). Aucune opération
générique `sg_op` ne ressort des profils hôtes des cartouches essayées : rien à convertir.
