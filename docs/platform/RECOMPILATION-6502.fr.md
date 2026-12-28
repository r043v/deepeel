# Recompilation 6502 et dérivés — contexte permanent

Audit initial du 28 décembre 2026. Sources de deepeel `514f5c3c` (travail en cours dans le noyau et les tests) et de `../m0boy` `6af54083`. Les constructions locales ont leur propre historique. Les chemins commençant par `recompiler/` et `targets/` sont relatifs à m0boy.

**Décision du 28 décembre 2026 — moteur commun spécialisé à la génération.** La SNES participe au moteur commun par le graphe, les régions, les appels et l’aiguillage. Le 65C816 conserve son décodeur, sa sémantique et son émission des instructions. La NES et la PCE conservent leur socle 8 bits. L’objectif prioritaire est de réduire fortement le nombre d’instructions hôte exécutées par instruction d’origine et le temps par trame, à fidélité vérifiée.

**Prochaine action — 6502-1a.** Compléter les mesures du témoin fixe m0boy `b54d0a91` sur les trois charges et les trames complètes. Reproduire ensuite le dépassement SNES en 1b, puis établir les tests de fidélité en 1c. L’ordre général reste Saturn, puis GBA et GP32.

**Témoin immuable.** Utiliser `b54d0a91b9223f400066d07228ada538564cbfe7` pour le fidèle avant les appels directs SNES de `9114d430`. Le portage possédait déjà certains appels directs à cette date. Identifier séparément la révision candidate, même après intégration dans la branche principale. Ne jamais substituer la tête de branche au témoin.

## Frontière du moteur commun

Le commentaire de `recompiler/include/m0boy/cpu/m6502/translator.h` décrit les limites de l’interface 8 bits actuelle. Le 65C816 détermine certaines longueurs d’instruction à partir de M/X/E, forme des adresses K:PC et facture les accès selon le bus. Le forcer dans les structures 16 bits actuelles introduirait des exceptions à chaque étape. Extraire les algorithmes réutilisables au-dessus des représentations propres aux processeurs.

| Responsabilité | Partage décidé | Spécialisation conservée |
|---|---|---|
| Décodage et effets | Contrat décrivant opérandes, effets, successeurs et contexte de sortie | Tables NES/PCE existantes et extensions HuC6280, décodeur 65C816 autonome, largeurs, drapeaux et débordements |
| Graphe et régions | Sélection depuis le profil, blocs, vivacité, formation des fonctions et placement des entrées | Identité du code, transitions de contexte et validité des vues |
| Émission et aiguillage | Choix des liens directs, retours gardés, repli et compteurs | Émission des opérations, pile, registres, accès au bus et gardes propres à la cible |
| Temps et attentes | Politique de contrôle des échéances et détection des attentes prouvées | Coûts, marges, IRQ, DMA, synchronisation des périphériques et coprocesseurs |

La spécialisation se fait dans le générateur. Aucun test de variante CPU dans la boucle chaude produite. Si une extraction introduit une régression reproductible ou impose des conditions SNES aux autres cibles, conserver localement la partie concernée et documenter la mesure. L’émetteur 65C816 peut rester un module distinct à terme.

## Architecture et périmètre constatés

Conserver le [modèle fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) comme oracle du [portage natif](../RECOMPILATION-PORTAGE.fr.md). Comparer aussi au mode interprété pour isoler les erreurs communes aux deux générations. Les coûts et priorités de l’[audit du 26 décembre](../RECOMPILATION-AUDIT.fr.md) sont des repères historiques. En particulier, les trois émetteurs produisent déjà des indications de prochaine entrée sur certaines sorties connues. Mesurer les recherches encore effectuées avant de modifier l’aiguillage.

- **Découverte.** Suivre `src/mach/{nes,pce,snes}_machine.c`, `src/explore/core_observe.c` et `core_closure.c` dans le même répertoire d’exploration. Appliquer la [norme de couverture](../COUVERTURE.fr.md) et le [contrat v1](../m0boy-consommation.fr.md). Distinguer début d’instruction, entrée dynamique, chemin forcé et cible déduite. Dans deepeel, indexer la ROM par `dp_rom_index`. Garder à part PC invité, contexte, version des octets en RAM et provenance de copie.
- **Socle NES et PCE.** Lire `recompiler/include/m0boy/cpu/m6502/translator.h` et `recompiler/src/cpu/m6502/translator.cpp`. Le traducteur partage sélection, construction des régions, analyse des drapeaux vivants et tables d’aiguillage. Chaque `recompiler/src/system/<cible>/emitter.cpp` fournit la vue mémoire, les instructions, les coûts et les accès matériels. En portage, les appels directs connus, les accès constants et les attentes remplacent une partie du travail de la machine fidèle.
- **SNES.** Le 65C816 possède actuellement un émetteur séparé dont la version initiale servira de témoin. La largeur des opérandes dépend de l’état du CPU. Le SA-1 est un second cas 65C816, à suivre séparément. Le SPC700, le DSP et le Super FX interviennent dans la synchronisation, hors du traducteur 6502. Aucune cible autonome 6502 générique ou 65C02 trouvée dans les systèmes de ce dépôt.

| Cible et option m0recomp | Identité du code et chemin actuel | Point à vérifier |
|---|---|---|
| [NES](nes/RECOMPILATION.fr.md) · 2A03 · `--nes-port` | `nes/generator.cpp::read_coverage` reconstruit PC et banque depuis l’offset PRG. Le générateur accepte NROM et UxROM (0 et 2). Pour un PRG de plus de 32 Kio, la dernière banque devient fixe à $C000, contexte $FF. `targets/nes/runtime/6502.c` assure le repli. | L’import ignore les jetons de vue et ramène la dernière banque à $C000. Reproduire la perte de la vue $8000 de bout en bout. La réussite de `nes_mmc3` dans deepeel ne démontre aucun support du mapper 4 par le générateur. |
| [PC Engine](pce/RECOMPILATION.fr.md) · HuC6280 · `--pce-port` | PC et huit MPR empaquetés, MPR0 en premier. `targets/pce/runtime/huc6280.c` consulte `pce_gen_lookup(pc, mpr_key)`. Le portage traite JSR et BSR et les attentes par ligne. | Après TAM, vérifier la toute prochaine lecture de code, les autres fenêtres et le retour d’IRQ. Distinguer HuCard et code chargé en RAM depuis le CD. |
| [SNES](snes/RECOMPILATION.fr.md) · 5A22/65C816 · `--snes-port` | K:PC et `snes_ctx_pack(K, DBR, D, P, E)` pour la banque, la page directe et M/X/E. L’émetteur suit les changements prouvés et coupe les chemins incertains. `targets/snes/runtime/snes_cpu.c` vérifie la fenêtre temporelle et peut imposer l’interpréteur avec `s9x_idle_skip`. | Vérifier les changements de largeur, les appels longs et le comptage résiduel. Dans `snes_sa1.c`, `snes_sa1_run` appelle `snes_interp_run`. Une réussite du CPU principal ne valide donc aucune traduction SA-1. |

## Vérification historique avant reconstruction du témoin

Depuis la racine de deepeel, avec les constructions existantes et des cartouches synthétiques uniquement, lancer les commandes suivantes.

```bash
ctest --test-dir build -R '^(nes|pce|snes_machine_dsy4|core_.*(6502|huc6280|nes|pce))' -j4 --output-on-failure
work=$(mktemp -d)
for system in nes pce snes; do
  python3 "../m0boy/tests/test_${system}_port.py" "$PWD/build/bin/m0recomp" "$work/$system" || break
done
```

Le filtre deepeel a donné **41/41**. Il couvre surtout la NES et la PCE. Le test SNES explicitement sélectionné porte sur DSY4. Le choix du compilateur est déterminant. Avec `../m0boy/build/bin/m0recomp`, la NES rejette `--nes-port` et les générations fidèles PCE et SNES échouent sur `stoull`. Ne pas attribuer ces erreurs aux sources courantes sans reconstruire. Les trois essais ci-dessous ont réussi avec `build/bin/m0recomp` dans des répertoires temporaires distincts.

| Test avec `build/bin/m0recomp` | Origine de la couverture et portée du verdict |
|---|---|
| NES réussi | `coverage_for` écrit la couverture. Le test vérifie appel direct, attente, absence de budget dans le C examiné et égalité PPM/WAV entre portage, fidèle et interprété. |
| PCE réussi | L’hôte interprété fournit dix trames de couverture. Comparaison PPM/WAV, image non uniforme, son non silencieux et contrôle de l’alias `--port`. |
| SNES réussi | L’hôte interprété fournit deux trames de couverture. Le test compare les images et un résumé d’état filtré par `stable()` qui retire `cycles` et `run_hash`. Il ne compare pas le son. |

**Écart concret au modèle de portage.** Le fichier produit `$work/snes/port/src/snes_gen.c` contient encore un contrôle `budget <= 0` à $80:801F et des débits `budget -= 3` pour les chargements suivants. Le test vérifie les accès matériels spécialisés et l’attente détectée. Sa réussite ne suffit pas à établir la suppression des cycles.

## Conformité par cible

Appliquer les six [conventions communes](../CONVENTIONS-PLATEFORMES.fr.md). Ce tableau indique les contrôles à exécuter. Consigner leur résultat et la révision à chaque reprise. Un nom de test seul ne vaut pas validation.

| Cible | a. Import v1 | b. Export des replis v1 | c. Régions et empreintes comparées à l’interpréteur | d. Un traducteur par processeur | e. Coût CPU | f. Aucune analyse statique dans m0recomp |
|---|---|---|---|---|---|---|
| NES | `cov_loop_nes` + UxROM en 2a | `cov_loop_nes` | `nes_end_to_end`, `nes_port_end_to_end` | `one_translator_per_processor` · m6502 | `bench_nes` | `cov_loop_nes` |
| PCE HuCard | `cov_loop_pce` | `cov_loop_pce` | `pce_end_to_end`, `pce_port_end_to_end` | `one_translator_per_processor` · m6502 | `bench_pce` | `cov_loop_pce` |
| SNES 5A22 | `cov_loop_snes` | `cov_loop_snes` | `snes_native_end_to_end`, `snes_recompilation_total`, `snes_port_end_to_end` + 1b | `one_translator_per_processor` · 65C816 | `bench_snes` | `cov_loop_snes` |
| PCE CD | `cov_loop_pcecd` | `cov_loop_pcecd` | `pce_cd_end_to_end` ; remplacement de code sous les mêmes MPR à écrire | `one_translator_per_processor` · m6502 | banc à écrire | `cov_loop_pcecd` |
| SNES SA-1 | — | — | non traduit : `snes_sa1_run` interprète | traducteur 65C816 à raccorder (6502-6) | à mesurer | — |

- Dans deepeel, `tests/cov_loop.py` vérifie le passage direct du profil, le réimport des manques et les empreintes. Pour (f), une couverture vide doit produire zéro instruction et une tête au plus une instruction. La découverte statique appartient à deepeel. La construction du graphe dans m0recomp reste limitée aux têtes du profil.
- Dans m0boy, `python3 tests/test_one_translator.py` a réussi à `b54d0a91` (10 processeurs contrôlés). Ce contrôle structurel vérifie les chemins des émetteurs. Il ne prouve ni la fidélité ni la traduction du SA-1. En 6502-4, adapter le contrôle aux passes extraites sans autoriser de doublon.
- Étendre la matrice lors de l’ajout de processeurs ou de supports. Pour chaque case absente, indiquer le test à écrire ou justifier la limite. Distinguer une source de test indisponible d’un succès.

## Mesures de départ et objectif

Le [premier audit](AUDIT-RECOMPILATION-6502.fr.md) utilisait un arbre m0boy en retard de 19 commits. Ses mesures restent historiques. Les valeurs ci-dessous concernent des boucles CPU synthétiques, en instructions hôte par instruction invitée. Le mode `native` du banc correspond au fidèle recompilé. Les [estimations du 26 décembre](../RECOMPILATION-AUDIT.fr.md) reposent sur une autre méthode.

Relevé du 28 décembre 2026 avec m0boy `b54d0a91`, scripts deepeel `514f5c3c` et binaire deepeel local existant (SHA-256 commençant par `2fe1d49443163ca1`). Le binaire deepeel n’a pas été reconstruit lors de cette contre-mesure. GCC 16.2.1, Ryzen 7 PRO 6850H. Médianes de cinq exécutions par mode, alternées sur un cœur fixé. Les empreintes des deux modes concordent pour chaque charge.

| Cible | Référence du dépôt | Fidèle b54d0a91 | Interprété | Instructions invitées | Instructions hôte du fidèle, min–max | Empreinte | Seuil indicatif du portage |
|---|---:|---:|---:|---:|---:|---|---:|
| NES | 8,52 | 8,51033 | 62,97122 | 352 352 | 2 998 630–2 998 632 | `6b21e127` | 4,26 |
| PCE | 21,31 | 21,25095 | 55,46544 | 1 135 978 | 24 140 611–24 140 614 | `6705459c` | 10,63 |
| SNES | 80,52 | 79,50486 | 831,66584 | 442 956 | 35 217 152–35 217 156 | `32659bf8` | 39,75 |

Le premier passage isolé SNES donnait 79,50517. Les sources générées sous `snes/proj/src` sont identiques à celles du témoin du premier audit. Ces chiffres confirment les ordres de grandeur sur le banc existant. Ils ne mesurent ni le temps par trame ni la fidélité à l’échéance longue de 1b.

### Reproduire le témoin sans changer de branche

Depuis la racine de deepeel. Épingler deepeel (`2015d247049a9a66bf284848d035b809517d083b`, publié sur `origin/master`) comme m0boy, et reconstruire les deux : le relevé ci-dessus utilisait un binaire deepeel local de `514f5c3c`, révision non publiée. Ce script révisé n'a pas encore été exécuté ; 6502-1a le valide et consigne les écarts. La construction de débogage concerne le générateur. Les programmes chronométrés sont compilés séparément par les bancs avec GCC, `-O3`, LTO et `-march=x86-64-v3` sur cet hôte.

```bash
(
  set -eu
  work=$(mktemp -d)
  echo "$work"
  export M0BOY_DIR="$work/m0boy" CMAKE_BUILD_PARALLEL_LEVEL=1
  export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy
  mkdir "$M0BOY_DIR" "$work/deepeel"
  git -C ../m0boy archive b54d0a91b9223f400066d07228ada538564cbfe7 | tar -xf - -C "$M0BOY_DIR"
  git archive 2015d247049a9a66bf284848d035b809517d083b | tar -xf - -C "$work/deepeel"
  cmake -S "$work/deepeel" -B "$work/dp" -G Ninja -DCMAKE_BUILD_TYPE=Release -DM0BOY_DIR="$M0BOY_DIR" -DBUILD_TESTS=OFF -DDP_LTO=OFF
  cmake --build "$work/dp" --target deepeel -j1
  cmake -S "$M0BOY_DIR" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG=-O0
  cmake --build "$work/build" --target m0recomp -j1
  python3 "$M0BOY_DIR/tests/test_one_translator.py"
  python3 "$work/deepeel/tests/bench_platforms.py" --deepeel "$work/dp/deepeel" --m0recomp "$work/build/bin/m0recomp" --work "$work/run" nes pce snes
)
```

Pour reproduire les médianes, fixer un cœur disponible et répéter cinq fois `perf stat -e instructions:u` sur chaque exécutable ci-dessous, en alternant les arguments `i` et `n` puis `n` et `i`. Le premier argument est le budget de cycles. Diviser le compte médian par les instructions invitées du tableau, après vérification des empreintes et du dénominateur (coups de couverture sur 40 trames NES/PCE, compteur interprété SNES).

| Exécutable sous `run/` | Budget |
|---|---:|
| `6502_nes/nes/nes_cpu_bench` | 1191233 |
| `6502_pce/pce/pce_cpu_bench` | 4768063 |
| `snes/snes_cpu_bench` | 2000000 |

Contrôler la présence des trois ratios dans `run/results.json`. Le pilote peut continuer après une erreur de cible. Conserver les références de `tests/bench_reference.json` pour les contrôles de régression existants.

### Critères pour les mesures complètes

**Premier objectif proposé** pour le portage natif sur la boucle de calcul et de mémoire ordinaire de chaque cible, diviser au moins par deux le coût CPU du fidèle épinglé en 6502-1a. Publier aussi le gain par rapport au portage déjà disponible. Sur les scénarios complets, exiger une baisse reproductible du temps par trame. Une boucle plus courte ne suffit pas à valider l’accélération d’un jeu.

1. **Fixer le travail invité.** Dans une exécution de référence instrumentée, compter les instructions d’origine effectivement exécutées entre deux repères déterministes. Vérifier ce nombre par le décompte analytique de la boucle synthétique. Garder ce même dénominateur pour tous les candidats, y compris si un appel disparaît ou si une attente est sautée. Séparer calcul actif et attente. Distinguer 5A22 et SA-1.
2. **Compter le travail hôte.** Mesurer en Release sans instrumentation de trace avec `perf stat -e instructions:u,cycles:u` sur l’intervalle correspondant, tous fils de l’hôte inclus. Pour isoler le CPU, exécuter N puis 2N tours à périphériques constants et diviser la différence d’instructions hôte par la différence d’instructions invitées. Vérifier la linéarité à 4N. Inclure appels, aiguillage, gardes, accès mémoire et replis. Si les compteurs sont indisponibles, signaler la mesure manquante.
3. **Vérifier la vitesse globale.** Rejouer les mêmes entrées pendant 600 trames après échauffement, sans limiteur ni synchronisation verticale, à rendu et son identiques. Rapporter instructions hôte totales par trame, ratio global sur le compte invité de référence et temps mural par trame. Isoler les coûts vidéo, audio et coprocesseurs par profilage. Sur GPU, attendre la fin du travail soumis. Ne pas attribuer au CPU un gain obtenu en déplaçant du travail vers le GPU.
4. **Comparer sur la même machine.** Figer compilateur, options, affinité, couverture et entrées. Alterner ancien et nouveau sur au moins cinq répétitions, publier médiane et dispersion. Comparer interpréteur, anciens fidèle et portage, puis nouveaux fidèle et portage. À résultat équivalent, refuser une régression reproductible du temps par trame. Conserver les valeurs brutes pour distinguer effet de la mutualisation et effet des optimisations.

| Révision, cible, mode, scénario | Instructions invitées de référence | Instructions hôte | Hôte/invitée | ms/trame | Replis et recherches par 1 000 instructions | Taille du code hôte | Fidélité |
|---|---:|---:|---:|---:|---:|---:|---|
| À remplir en 6502-1a | — | — | — | — | — | — | — |

## Plan de reprise en six étapes

Les sous-étapes 1a, 1b, 1c, 2a et 2b sont chacune une unité de reprise. 1b enquête sur un écart déjà présent dans le témoin : elle ne bloque ni 1c ni 2a, seulement 2b. Après chacune, consigner le résultat et la prochaine action. Aucun déplacement de code commun avant la validation de l’alias UxROM.

### 6502-1a — établir les mesures

Reconstruire deepeel et m0recomp à révisions épinglées. Conserver les binaires du témoin, du candidat et des portages existants. Étendre `tests/bench_platforms.py` et le banc NES/PCE délégué à `../m0boy/tests/6502_bench.py` pour N/2N/4N. Mesurer séparément RAM et calcul sans appels, appels et branchements, puis accès matériels et interruptions. Profiler le SPC700 et le DSP sur des trames complètes.

**Sortie.** Archiver les commandes, les valeurs brutes, les dispersions et les empreintes. Écarter les scénarios où le travail invité diffère et les transmettre à 1b. Le relevé synthétique initial ne suffit pas à clore 1a.

### 6502-1b — expliquer le dépassement SNES

**Cas bloquant SNES du premier audit, à reproduire sur le témoin épinglé.** À 2 000 000 cycles demandés, les quatre variantes et l’interpréteur finissent à 2 000 001. À 20 000 000, l’interpréteur finit à $8010 et les quatre variantes à $801C après 20 000 011 cycles. Les trois champs observés concordent à échéance réalignée. Cette observation ne justifie pas le dépassement. Balayer les échéances autour de JSR/RTS avec `deepeel desync`, en mode précis puis rapide. Capturer registres complets, bus, échéances et IRQ. Corriger la cause ou démontrer que l’écart respecte le contrat du mode concerné et ne décale aucun événement. Conserver le test de régression. En précis, comparer aussi `cycles` et `run_hash` sans filtrage et contrôler le son sur un scénario système.

**Sortie.** Conserver la capture de référence, un cas minimal et un test automatique qui vérifie la limite temporelle aux échéances voisines.

### 6502-1c — établir les tests de fidélité

Décaler un événement de part et d’autre d’une frontière de région. Couvrir $2002, sprite zéro, NMI et DMA sur NES, vitesse, transfert en bloc et IRQ raster sur PCE, IRQ H/V, HDMA et échanges SPC700 sur SNES. Modifier une routine copiée en RAM et prouver l’invalidation de l’ancienne version. Exiger la parité aux frontières observables avant de valider les gains.

#### Tests CPU à conserver

- **Références CPU externes.** Choisir un corpus adapté à la variante (nestest, Klaus Dormann ou SingleStepTests selon le cas). Ajouter un
  CTest qui prend le corpus par une variable d'environnement, hors dépôt, « skip » sans lui, en interprété, précis et
  rapide. À faire **avant** de déplacer du code entre émetteurs.
- **Différentiel aléatoire** code généré contre interpréteur, par cible, avec graines reproductibles et réduction des échecs. Couvrir banques, appels, tables de sauts, pile
  manipulée, code modifié, interruptions à échéances aléatoires, couverture complète puis amincie.
- **À vérifier sur NES**, chacun par un test écrit d'après la documentation : moment de prise d’IRQ selon les valeurs précédente et nouvelle de I
  après `CLI`, `SEI` et `PLP` (l'interpréteur teste `I` directement) ; détournement de `BRK`/IRQ par une NMI ;
  lectures factices de l'adressage indexé (visibles sur `$2002`, `$2007`, `$4015`) ; double écriture des instructions
  lecture-modification-écriture sur un registre ou un mapper ; vol de cycles par le DMC pendant un DMA.
- **HuC6280** : drapeau `T`, mode décimal, `TAM` au milieu d'une région, transferts en bloc interrompus.
- **65C816** : mode décimal 16 bits, mode émulation (`E`), adresses qui bouclent dans la banque ou en page directe,
  `MVN`/`MVP` interrompus, `WAI`/`STP`.

**Sortie.** Publier par variante les suites exécutées, les corpus absents, les graines et les cas réduits. Vérifier les empreintes avec couverture complète et amincie. Toute divergence reste suivie dans desync.

### 6502-2a — préserver les deux vues UxROM dès la couverture

Générer avec `tests/build_fixtures.py` une UxROM de quatre banques de 16 Kio. Depuis la fenêtre fixe, appeler deux routines à $8000 qui écrivent deux signatures distinctes en RAM, puis sélectionner la dernière banque à $8000. Placer le pilote hors des offsets testés et appeler les mêmes octets successivement à $8000 et à $C000. Exporter la couverture v1 de deepeel et l’utiliser sans retouche dans m0recomp. Vérifier les offsets PRG, les entrées traduites et les signatures dans l’ordre de l’interpréteur. Localiser tout alias perdu entre observation, export, import et aiguillage. Un repli ne doit pas masquer une entrée absente.

- **UxROM.** Tester séparément l’export deepeel (`cov_windows`, `cov_context` et allocation de `win`) et celui de l’hôte m0boy. Lire les vues `@` et contextes `~` disponibles à l’import, déduire le PC depuis l’offset en dernier recours. Normaliser la fenêtre fixe à $FF et éviter de multiplier les coups. Écarter cette charge des mesures tant que le trajet complet reste invalide.

**Sortie.** Ajouter un test qui échoue si une seule des vues $8000 et $C000 de la dernière banque disparaît. Contrôler les deux producteurs, le réimport et les entrées réellement exécutées. Exiger les signatures de l’interpréteur et zéro repli aux entrées attendues avant de modifier le graphe commun.

### 6502-2b — valider les optimisations SNES sur la révision candidate

Comparer le candidat au témoin `b54d0a91` de 1a. Si les changements de `9114d430` sont déjà publiés, identifier leur révision intégrée et les mesurer sans les appliquer une seconde fois. Sinon, évaluer leur intégration séparément. Les chiffres suivants proviennent du [premier audit](AUDIT-RECOMPILATION-6502.fr.md), sur une boucle avec un JSR par tour. Refaire la comparaison à quatre variantes depuis le témoin épinglé avant de conclure.

| Variante | Hôte/invitée | Temps médian du processus |
|---|---:|---:|
| Témoin | 79,50 | 3,647 ms |
| Appels directs seuls | 61,78 | 3,348 ms |
| Table de division par six seule | 77,50 | 3,606 ms |
| Ensemble | 59,41 | 3,359 ms |

Priorité aux appels directs JSR/JSL entre régions. Vérifier marge temporelle, profondeur maximale, changement de banque, pile manipulée, reprise au PC et contexte attendus, sortie sur IRQ et repli. Essayer aussi une boucle sans appel et des retours imprévisibles. Les deux optimisations combinées réduisent le nombre d’instructions de 25,3 % et la durée médiane de 7,9 %. Le gain temporel supplémentaire de la table reste à démontrer. Décider de son intégration indépendamment des appels.

**Sortie.** Archiver pour chaque transformation les mesures répétées et les contrôles de 6502-1a à 1c. Rejeter toute régression reproductible de fidélité ou de temps par trame. Depuis 59,41 il resterait environ 33 % de coût CPU à retirer pour atteindre 39,75.

### 6502-3 — réduire les coûts mémoire, les sauvegardes et l’aiguillage

Classer les postes par instructions hôte consommées sur les profils de 6502-1a. Activer et mesurer chaque transformation séparément, puis ensemble. Examiner le désassemblage pour vérifier que le compilateur hôte a effectivement éliminé le travail visé.

- Garder les registres invités en variables locales entre blocs. Propager constantes et largeurs, éliminer calculs de drapeaux et écritures mortes, matérialiser l’état aux sorties observables, IRQ et replis.
- Enchaîner les blocs prouvés et résoudre les appels directs. Pour les retours, vérifier adresse, pile et contexte avant de court-circuiter l’aiguilleur. Mesurer recherches et sauvegardes évitées.
- Mettre en ligne les accès RAM/ROM prouvés. Sortir les gardes invariantes des boucles quand le mapping reste stable. Conserver les effets de bus, les écritures de mapper et les lectures sensibles au temps.
- En fidèle, amortir les contrôles de budget jusqu’à l’échéance prouvée. Contrôler aussi la taille du code et les cycles hôte pour éviter qu’une expansion excessive ralentisse l’exécution.

**Sortie.** Pour chaque cible, publier avant et après les instructions hôte par instruction invitée, les sauvegardes, recherches et replis par millier d’instructions, la taille du code et les temps par trame. Séparer les gains indépendants des effets combinés. Ne conserver que les transformations validées sur les chemins concernés.

### 6502-4 — généraliser les optimisations dans le moteur commun

1. Extraire la sélection et la formation des régions en paramétrant la clé et les successeurs. Conserver les PC 16 bits NES/PCE et K:PC sur 24 bits utiles côté SNES. Distinguer contexte d’entrée et contexte après instruction (`follow_ctx`). Une valeur inconnue impose une garde ou une sortie comptée.
2. Partager l’analyse des drapeaux vivants sur les effets déclarés par chaque décodeur. Reprendre de la SNES le principe des marges par entrée et région. Laisser `may_io`, `max_cost` et les règles de bus dans la spécialisation concernée.
3. Partager les décisions d’enchaînement, d’appel direct et de reprise gardée dont le gain est démontré. Garder les détails JSR/BSR, JSL/RTL et les changements de contexte dans les variantes.

Valider sur PCE un TAM simple puis multiple, le même PC sous deux vues MPR et BSR/RTS. Sur SNES, décoder au même PC deux largeurs d’immédiat sous REP/SEP, puis tester XCE, PLB, le passage par $FFFF et JSL/RTL. Comparer longueurs, cibles, contextes et écritures. Vérifier que les boucles NES/PCE ne paient aucun traitement 24 bits inutile.

**Sortie.** Basculer une passe à la fois. Comparer à l’émetteur témoin les entrées prises, l’état aux frontières, les replis, le désassemblage et le temps. Archiver les raisons de toute spécialisation maintenue. Retirer seulement les anciennes implémentations devenues redondantes après validation.

### 6502-5 — achever le portage natif sans comptage de cycles sur les chemins convertis

Former les fonctions natives avec le graphe commun et les conventions d’appel du CPU. Commencer par la LoROM synthétique où le budget résiduel est observé. Remplacer les boucles d’attente prouvées par des rendez-vous à la trame, à la ligne ou à l’événement requis. Vérifier l’absence de débit de cycles sur les chemins convertis, le nombre de réveils, les écritures visibles, l’image et le son. Compter les passages restants par le fidèle ou l’interpréteur. Rejouer le banc complet et publier l’écart à l’objectif pour chaque cible.

**Sortie.** Inspecter le C et le code hôte, publier la proportion dynamique convertie et le coût restant par cause. Comparer au fidèle initial et au portage précédent. Conserver le fidèle sélectionnable, l’interpréteur de référence et la fenêtre commune.

### 6502-6 — étendre la compatibilité selon les profils

- **NES.** Traiter MMC1, MMC3, CNROM avec changement CHR et AxROM un par un, chaque mapper avec sa cartouche synthétique. Compter la part des opcodes non officiels interprétés puis traduire les variantes stables utilisées.
- **Code modifiable.** Compter RAM et PRG-RAM NES, WRAM SNES et vues PCE CD. Le chargement IPL PCE CD est déjà traduit à `b54d0a91` depuis `eac3db7c`. Tester le remplacement du code sous les mêmes MPR. Utiliser des versions gardées par les octets et leur provenance, sur le modèle de `cpu/z80/ram_code.cpp`.
- **Coprocesseurs.** Réutiliser la sémantique 65C816 pour le SA-1 avec son propre bus et son ordonnancement. Selon les profils, ouvrir des chantiers séparés pour le SPC700 et le Super FX. Consigner une décision pour chaque processeur.

**Sortie.** Pour chaque extension, vérifier import et export v1, entrées effectivement traduites, parité avec l’interpréteur et coût. Relier chaque résultat à un test ou à une limite justifiée. Garder la découverte du code dans deepeel et la sélection du profil dans m0recomp.

## Conventions de reprise

- Une étape ou sous-étape par reprise, dans un arbre de travail isolé, sans publication automatique. Signer avec l’identité de l’intervenant réel selon `AGENTS.md`.
- Compiler et tester en série avec `-j1` et `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`. La commande historique en `-j4` ci-dessus documente le relevé initial. Garder le LTO du banc pour les comparaisons de performance. Isoler les mesures sans LTO dans une série de diagnostic.
- Aucun corpus externe dans les dépôts, aucun code repris d’un autre émulateur. Ne jamais modifier une référence pour masquer un écart. Indiquer les contrôles non exécutés.
- Consigner ici date, révisions, binaire effectivement utilisé, commandes, scénario, résultats et prochaine action vérifiable. Reporter les détails propres à chaque machine dans son journal. Si le noyau change, lancer aussi `ctest --test-dir build --output-on-failure`.
- Pour toute divergence d’exécution, utiliser `deepeel desync` contre une référence identifiée. Si une analyse manuelle est nécessaire, généraliser le diagnostic dans desync, le tester sur la capture et le commiter. Aucune exception par jeu.
- Garder les ROMs réelles hors dépôt. Pour un film, résoudre les métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py` et arrêter si l’API TASVideos ne le résout pas. Les observations sur une machine logicielle ne constituent pas des mesures matérielles.
