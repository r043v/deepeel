# Recompilation Z80 — contexte permanent et plan de reprise

Audit du 28 décembre 2026. Deepeel `514f5c3c` (arbre de travail modifié, notamment le noyau et les tests), m0boy `6af54083` dans `../m0boy`. Les essais utilisent les constructions locales existantes. Ces révisions repèrent les sources lues, sans garantir la provenance des binaires.

**Prochaine action — Z0 puis Z1** (voir « Étapes ajoutées »). Pour Z1, prouver sur une cartouche SMS synthétique que la couverture produite par deepeel sélectionne la bonne instruction après un changement de banque au même PC. Les tests de portage actuels fournissent eux-mêmes la couverture. Garder la priorité générale Saturn, puis GBA et GP32.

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
| Z1 — chaîne complète | Générer une fixture SMS avec deux banques donnant des résultats distincts au même PC. Utiliser le véritable export deepeel puis régénérer le projet avec `--coverage`. Vérifier les deux contextes dans l’export, les deux destinations dans le C et le résultat après commutation dans les trois exécutions. Ajouter le cas au test de boucle de couverture. |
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
Mesurer avec `tests/bench_platforms.py` (deepeel) avant et après chaque étape, sans LTO et avec, et consigner aussi
les reculs. Mesurer séparément le temps passé dans le Z80, la vidéo et le son : sur Master System la vidéo dominait.
Pour les coprocesseurs, compter la part des instructions réellement exécutées en natif, pas seulement compilées.

## Étapes ajoutées

| Étape | Travail et condition de sortie |
|---|---|
| Z0 — base saine (avant Z1) | Partir de `origin/main` à jour (le Z80 Neo Geo y change : reprise à toute instruction, compteur R différé). Reconstruire `m0recomp`, refaire le relevé de vérification, relever les coûts des sept cibles. |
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
