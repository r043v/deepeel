# Recompilation Z80 — contexte permanent et plan de reprise

Audit du 28 décembre 2026. Deepeel `514f5c3c` (arbre de travail modifié, notamment le noyau et les tests), m0boy `6af54083` dans `../m0boy`. Les essais utilisent les constructions locales existantes. Ces révisions repèrent les sources lues, sans garantir la provenance des binaires.

**Prochaine action — Z1bis** (voir « Étapes ajoutées » ; Z0 et Z1 sont faits le 28 décembre, journal ci-dessous). Z0 a relevé les coûts des sept cibles et la base de vérification est verte ; Z1 a ajouté `cov_loop_sms_bank`, qui exporte les deux banques SMS au même PC, vérifie les deux destinations du C et les trois exécutions (interprété, précis, rapide). Garder la priorité générale Saturn, puis GBA et GP32.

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
| Z2 — fidélité commune | Décliner les cas des quatre premières lignes. Ajouter EI différé, HALT, préfixes DD/FD-CB, répétitions interrompues et pile de retour modifiée. Exiger la même première suite d’évènements et les mêmes états aux échéances en interprété, précis et rapide. |
| Z3 — son | Commencer par Mega Drive puis NGP et Neo Geo. Prouver qu’une région est réellement exécutée, invalider une version, observer le repli puis la retraduction. Pour Neo Geo changer la banque à PC identique. Comparer commandes, IRQ/NMI, réponses et audio avec la référence. Tester aussi une couverture vide et la saturation des pages. |
| Z4 — portage | Sur SG-1000 puis SMS, GG et MSX, relever les appels indirects, les attentes manquées et les opérations génériques les plus exécutées. Convertir une fonction à la fois, valider aux frontières observables et garder le mode fidèle sélectionnable. N’étendre au son qu’après Z3. |
| Z5 — campagne | Rejouer à entrées fixes hors dépôt, mesurer à durée et options identiques. Publier par cible les instructions couvertes, compilées, exécutées en natif, génériques et interprétées, les causes de repli, les attentes, le coût CPU et le coût vidéo/audio séparés. Distinguer les compteurs statiques des compteurs dynamiques. |

Pour chaque étape, ajouter ici les deux révisions, la construction utilisée, les commandes, les résultats et le prochain cas reproductible. Reporter les détails propres à la machine dans son journal. Générer les fixtures dans le répertoire de construction. Pour un TAS, résoudre ses métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py` et arrêter si la résolution échoue.

## Manques relevés à la relecture (28 décembre 2026)

Relecture du code de m0boy `b54d0a91`, sans exécution nouvelle. « À vérifier » désigne une hypothèse non démontrée.

### Ce que le plan ci-dessus ne disait pas

| Manque | Constat dans le code | À faire |
|---|---|---|
| Code en RAM des Sega 8 bits et MSX | Le runtime interprète tout PC ≥ `$C000`. `--ram-image` compile un instantané GG/SMS, documenté comme expérimental et divergent (`MULTI_SYSTEM.fr.md`). `emit_ram_code` ne sert qu'à la Mega Drive et à la NGP. | Traduire ces lignes RAM de la couverture avec `emit_ram_code` (gardes d'octets), pour SG-1000, SMS, GG, MSX et la RAM de cartouche. Retirer `--ram-image` une fois couvert. |
| RAM du Z80 Neo Geo | `NeoPlatform::fits` refuse PC ≥ `$F800`. | Mesurer ce que M1 et SM1 y exécutent ; même traitement par version de RAM si c'est non nul. |
| Miroir et fenêtre du Z80 Mega Drive | La génération écarte toute adresse ≥ `$2000` : miroir `$2000–$3FFF` et fenêtre 68000 `$8000–$FFFF` restent interprétés. | Replier le miroir sur la RAM ; compter les exécutions par la fenêtre avant de décider. |
| Opérandes automodifiés | À une adresse, un opcode vu avec trois opérandes ou plus est exclu (`variants < 3`) ; au-delà de 16 pages, l'instruction est perdue sans compteur. | Lire l'opérande patché en RAM à l'exécution au lieu d'exclure ; publier les deux compteurs d'omission. |
| MEMPTR/WZ | Non modélisé : `BIT n,(HL)` a des bits X/Y faux (66 tests ZEXALL sur 67). | Ajouter WZ au cœur commun et au traducteur, calculé seulement quand un `BIT n,(HL)` peut le lire ; mesurer le coût. |
| Autres cas non documentés du Z80 | À vérifier : X/Y de `SCF`/`CCF` après une instruction qui n'écrit pas F (registre Q), `PV` de `LD A,I`/`LD A,R` interrompu, drapeaux des répétitions de blocs interrompues. | Tests écrits d'après la documentation, puis corrigés dans le cœur et les trois chemins. |
| Modes d'interruption | IM 0 avec une instruction autre que `RST` met la CPU en faute. | Vérifier le vecteur IM 0/IM 2 fourni par chaque machine ; NMI pendant `HALT`, juste après `EI`, et pendant une répétition. |
| Temps du bus MSX | Aucune trace de l'état d'attente ajouté à chaque cycle M1 sur MSX. À vérifier contre la documentation MSX. | S'il manque : le compter dans l'interpréteur, le chemin rapide et le traducteur, via un paramètre de `Platform`. |
| Temps du bus Mega Drive | À vérifier : pénalité d'accès du Z80 au bus 68000 et au VDP, effet sur le 68000. | Test d'après la documentation Sega avant tout changement. |
| Latence d'interruption du mode rapide | Synchronisation aux têtes de boucle ; `sync_cycles` la borne seulement s'il est posé. | Mesurer le retard maximal par cible et consigner la borne retenue. |

### Vérification à outiller

- **Référence CPU.** Les résultats ZEXDOC/ZEXALL cités dans `MULTI_SYSTEM.fr.md` n'ont pas de test dans `tests/`.
  Ajouter un CTest qui prend le corpus par une variable d'environnement (ZEXALL ou SingleStepTests Z80, hors dépôt,
  « skip » sans lui) et qui le passe en interprété, précis et rapide. `test_z80_fast` ne compare pas le code **généré**.
- **Différentiel du code généré.** Un test à graine fixe par cible : programmes aléatoires avec appels, sauts
  indirects, `DD`/`FD`/`CB`/`ED`, écritures de banque et code écrit en RAM, interruptions à des échéances
  aléatoires, couverture complète puis amincie ; même empreinte d'état qu'avec l'interpréteur. La Neo Geo en a un
  (`tests/test_neogeo_z80_random.py`) : le généraliser dans un module partagé, pas le copier sept fois.
- **Retour de couverture.** Les quatre Z80 principaux et les trois coprocesseurs ont un export v1. Ajouter par cible
  le test « profil aminci → manques exportés → régénération → plus de manque ».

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
| Z1bis — filet | CTest de référence CPU et différentiel commun du code généré. Sortie : les sept cibles passent, ou chaque échec a un cas réduit. |
| Z2bis — CPU | MEMPTR, cas non documentés, modes d'interruption, temps MSX et Mega Drive. Un point par commit, test d'abord. |
| Z3bis — code en RAM | `emit_ram_code` pour les Sega 8 bits, MSX et la Neo Geo ; miroir Mega Drive ; opérandes patchés. Sortie : aucune exécution RAM couverte ne reste interprétée sans motif compté. |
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
