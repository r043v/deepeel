# Recompilation 6502 et dérivés — contexte permanent

Audit initial du 28 décembre 2026. Sources de deepeel `514f5c3c` (travail en cours dans le noyau et les tests) et de `../m0boy` `6af54083`. Les constructions locales ont leur propre historique. Les chemins commençant par `recompiler/` et `targets/` sont relatifs à m0boy.

**Décision du 28 décembre 2026 — moteur commun spécialisé à la génération.** La SNES participe au moteur commun par le graphe, les régions, les appels et l’aiguillage. Le 65C816 conserve son décodeur, sa sémantique et son émission des instructions. La NES et la PCE conservent leur socle 8 bits. L’objectif prioritaire est de réduire fortement le nombre d’instructions hôte exécutées par instruction d’origine et le temps par trame, à fidélité vérifiée.

**Plan clos au 31 décembre 2026** (6502-1a à 6, voir les journaux et la décision de clôture en fin de document).
Prochaine action : aucune.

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

Depuis la racine de deepeel. Épingler deepeel (`2015d247049a9a66bf284848d035b809517d083b`, publié sur `origin/master`) comme m0boy, et reconstruire les deux : le relevé ci-dessus utilisait un binaire deepeel local de `514f5c3c`, révision non publiée. Ce script révisé a été exécuté tel quel en 6502-1a (enveloppé par `TMPDIR` et `systemd-run ... nice` autour des compilations) : il a réussi sans correction fonctionnelle, les écarts avec le tableau sont consignés au Journal. La construction de débogage concerne le générateur. Les programmes chronométrés sont compilés séparément par les bancs avec GCC, `-O3`, LTO et `-march=x86-64-v3` sur cet hôte.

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

**État au 29 décembre 2026 (NES seulement).** La partie NES est couverte par les commits m0boy `07183d9d`, `79bb54df`, `c2951d53` et `4ad8fbfc` ; les CTests `nes_reference_corpus` (nestest.nes par `M0BOY_NES_CORPUS`/`NES_CORPUS`, ignoré 77 sans le fichier), `nes_diff_nrom`, `nes_diff_uxrom`, `nes_fidelity_boundaries` et `nes_fidelity` passent. La partie PCE et SNES est établie le même jour (journal « 6502-1c, PCE et SNES » en fin de document).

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
  Fait le 30 décembre, avec cartouche synthétique dans `test_nes_e2e.py` : CNROM, AxROM et MMC1 (≤ 256 Kio de PRG ; le code traduit suppose la dernière banque en $C000, l’interpréteur reprend sinon ; pas de portage ; non modélisés : écriture consécutive ignorée, coupure de la PRG-RAM, SUROM). MMC3 : interpréteur seulement depuis le 30 décembre (`--nes-interp` ; fenêtres PRG de 8 Kio, pages CHR de 1 et 2 Kio, IRQ comptée une fois par ligne affichée et non sur les fronts A12 ; PRG ≤ 512 Kio, CHR ≤ 256 Kio ; protection de la PRG-RAM et quatre écrans non modélisés ; rendu Vulkan non vérifié). Depuis le 30 décembre, seule la fenêtre fixe `$E000-$FFFF` (toujours les 8 derniers Kio) est traduite et relevée par la couverture ; le mode précis égale l’interpréteur sur la cartouche synthétique, le mode rapide affiche la même image. Les fenêtres commutables `$8000-$DFFF` sont aussi traduites à partir d’une couverture : le contexte nomme la fenêtre et la banque de 8 Kio, une écriture mapper qui déplace le code fait sortir de la région, et la couverture est relevée par banque de 8 Kio. La marche statique ne suit pas un saut d’une fenêtre à une autre (banque inconnue). Sur les ROM de test `mmc3_test` 1-clocking, 2-details et 5-MMC3 (600 trames), la traduction précise de la fenêtre fixe égale l’interpréteur. Non essayé sur un jeu. L’écran unique d’AxROM est rendu en Vulkan (30 décembre : `nes_vulkan` couvre les quatre modes de miroir). Un changement de banque CHR en cours de trame est suivi ligne par ligne par le rendu Vulkan (vérifié dans `nes_vulkan`, 30 décembre).
  Les opcodes non officiels stables (LAX, SAX, SLO, RLA, SRE, RRA, DCP, ISC, ANC, ALR, ARR, AXS, SBC $EB, NOP) sont traduits, parité précise avec l’interpréteur ; les instables et JAM restent à l’interpréteur.
  Différentiel aléatoire NES (30 décembre, CTest `nes_random`) : opcodes documentés et non officiels stables, `JSR`, `JMP (ind)`, `RTS` empilé à la main, `BRK`, code automodifié en RAM, DMA OAM, NMI et IRQ de l’APU sur NROM ; mode précis sans couverture, à couverture entière et amincie égal à l’interpréteur (empreinte : registres, cycles, RAM, vidéo) sur dix-huit graines, environ 4 % des instructions interprétées sur la graine mesurée. Aucun écart. Ni mapper, ni mode rapide, ni portage dans ce test.
  Différentiel aléatoire SNES (30 décembre, CTest `snes_random`) : tous les modes d’adressage, les deux largeurs de A et des index, mode émulation, déplacement de la page directe et de la banque de données, `MVN`/`MVP`, appels par table, code automodifié en WRAM, `BRK`, `COP`, `WAI`, NMI et IRQ de temporisateur. La graine 8 a trouvé un défaut réel, localisé par `desync syncpoints` : après `CLI` ou `REP #$04`, une région traduite continuait malgré une IRQ en attente, prise une instruction plus tard que par l’interpréteur ; la région en sort désormais. Seize graines, couverture entière et amincie ; mode précis sur LoROM sans coprocesseur seulement.
- **Code modifiable.** Compter RAM et PRG-RAM NES, WRAM SNES et vues PCE CD. Le chargement IPL PCE CD est déjà traduit à `b54d0a91` depuis `eac3db7c`. Tester le remplacement du code sous les mêmes MPR. Utiliser des versions gardées par les octets et leur provenance, sur le modèle de `cpu/z80/ram_code.cpp`.
  Comptage NES fait le 30 décembre : sous `NES_GEN_STATS`, `nes_host` donne les passages à l’interpréteur qui commencent en RAM ou PRG-RAM. Aucun jeu mesuré.
  Comptages SNES et PCE faits le même jour : `SNES_GEN_STATS` (instructions interprétées en WRAM) et `PCE_GEN_STATS` (passages à l’interpréteur qui commencent hors de la ROM HuCard ou BIOS). Vérification de syntaxe seulement ; aucun jeu mesuré. La traduction des versions gardées du code en RAM reste à faire.
- **Coprocesseurs.** Réutiliser la sémantique 65C816 pour le SA-1 avec son propre bus et son ordonnancement. Selon les profils, ouvrir des chantiers séparés pour le SPC700 et le Super FX. Consigner une décision pour chaque processeur.

**Sortie.** Pour chaque extension, vérifier import et export v1, entrées effectivement traduites, parité avec l’interpréteur et coût. Relier chaque résultat à un test ou à une limite justifiée. Garder la découverte du code dans deepeel et la sélection du profil dans m0recomp.

## Conventions de reprise

- Une étape ou sous-étape par reprise, dans un arbre de travail isolé, sans publication automatique. Signer avec l’identité de l’intervenant réel selon `AGENTS.md`.
- Compiler et tester en série avec `-j1` et `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`. La commande historique en `-j4` ci-dessus documente le relevé initial. Garder le LTO du banc pour les comparaisons de performance. Isoler les mesures sans LTO dans une série de diagnostic.
- Aucun corpus externe dans les dépôts, aucun code repris d’un autre émulateur. Ne jamais modifier une référence pour masquer un écart. Indiquer les contrôles non exécutés.
- Consigner ici date, révisions, binaire effectivement utilisé, commandes, scénario, résultats et prochaine action vérifiable. Reporter les détails propres à chaque machine dans son journal. Si le noyau change, lancer aussi `ctest --test-dir build --output-on-failure`.
- Pour toute divergence d’exécution, utiliser `deepeel desync` contre une référence identifiée. Si une analyse manuelle est nécessaire, généraliser le diagnostic dans desync, le tester sur la capture et le commiter. Aucune exception par jeu.
- Garder les ROMs réelles hors dépôt. Pour un film, résoudre les métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py` et arrêter si l’API TASVideos ne le résout pas. Les observations sur une machine logicielle ne constituent pas des mesures matérielles.

## Journal

### 28 décembre 2026 — 6502-1a : mesures du témoin et du candidat

**Révisions, binaires et conditions.** deepeel épinglé `2015d247049a9a66bf284848d035b809517d083b` (archive git), reconstruit en Release (`DP_LTO=OFF`) : binaire `deepeel` SHA-256 `7485a72f7a856ea19e1f25b856f2f48dea39144ac8328f9b796409968705d113`. m0boy témoin `b54d0a91b9223f400066d07228ada538564cbfe7`, reconstruit en Debug (`CMAKE_CXX_FLAGS_DEBUG=-O0`) : `m0recomp` SHA-256 `177e11579b9b093ba74caceb2893e40647c83426873a9f2f052b75ab954823f0`. La tête de la branche `ds-6502-1228` de m0boy avant le commit des bancs était cette même révision `b54d0a91` ; après le commit `d46964d1` (bancs 6502-1a), `git diff --name-only b54d0a91..HEAD` ne liste que `tests/6502_bench.py` (aucun fichier de `recompiler/` ni de `targets/`), donc le candidat et le témoin ont le même code de recompilation et les mêmes mesures ; le portage est le même binaire lancé avec `--nes-port`, `--pce-port` ou `--snes-port`. Toutes les compilations ont été lancées par `systemd-run --user --scope -q --slice=claude.slice nice` avec `CMAKE_BUILD_PARALLEL_LEVEL=1` et `-j1`, sous `TMPDIR=/run/media/m/Windows/nights/ds/r6502/tmp`, avec `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`. Les bancs sont compilés avec GCC 16.2.1, `-O3`, LTO (`-flto=auto -fno-fat-lto-objects`) et `-march=x86-64-v3` sur AMD Ryzen 7 PRO 6850H. Les nombres sont des observations d'outil (`perf stat -e instructions:u`) sur cartouches synthétiques, pas des mesures matérielles.

**Étape 1 — reproduction du script du plan.** Le script de la section « Reproduire le témoin sans changer de branche » a été exécuté depuis la racine de deepeel (enveloppé par `TMPDIR` et `systemd-run ... nice` autour des `cmake`, le script fixant déjà `CMAKE_BUILD_PARALLEL_LEVEL=1`, `-j1` et les variables SDL). Aucune correction fonctionnelle n'a été nécessaire ; seul son commentaire « n'a pas encore été exécuté » est remplacé par ce journal. Le dossier de travail est `/run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ`. `python3 "$M0BOY_DIR/tests/test_one_translator.py"` a imprimé `one translator per processor: 10 processors checked`. Le relevé unique du script donne NES `native=8.53 interp=62.99`, PCE `native=21.26 interp=55.47`, SNES `native=79.52 interp=831.68`. Les médianes de cinq répétitions alternées `i`/`n` aux budgets du plan (`1191233`, `4768063`, `2000000`) sur les exécutables du dossier `run/` donnent :

| Cible | Mode | Brut (5 mesures) | Médiane | Hôte/invitée | Empreinte | Tableau du plan | Écart |
|---|---|---:|---:|---:|---|---:|---:|
| NES | interprété | 22194084, 22194083, 22194079, 22194077, 22194080 | 22194080 | 62.98838 | `6b21e127` | 62,97122 | +0,027 % |
| NES | fidèle | 3004942, 3004927, 3004925, 3004926, 3004926 | 3004926 | 8.52819 | `6b21e127` | 8,51033 | +0,210 % |
| PCE | interprété | 63013407, 63013408, 63013405, 63013408, 63013410 | 63013408 | 55.47062 | `6705459c` | 55,46544 | +0,009 % |
| PCE | fidèle | 24146496, 24146498, 24146502, 24146497, 24146496 | 24146497 | 21.25613 | `6705459c` | 21,25095 | +0,024 % |
| SNES | interprété | 368397719, 368397726, 368397719, 368397722, 368397725 | 368397722 | 831.68017 | `32659bf8` | 831,66584 | +0,002 % |
| SNES | fidèle | 35223769, 35223741, 35223738, 35223735, 35223742 | 35223741 | 79.51973 | `32659bf8` | 79,50486 | +0,019 % |

Les empreintes sont identiques entre les deux modes pour chaque cible ; les écarts avec le tableau sont inférieurs à 0,21 % (bruit de mesure et binaire deepeel reconstruit, l'ancien binaire local `2fe1d494…` n'étant pas réutilisé).

**Étape 2 — extension des bancs.** `m0boy/tests/6502_bench.py` accepte `--n2n4n` (et `--json`) sans changer le banc par défaut ni la sortie `native`/`interp` ; `memscan/tests/bench_platforms.py` accepte `--n2n4n` et transmet l'option à NES/PCE, puis ajoute les scénarios SNES. `tests/bench_reference.json` n'est pas modifié et `--check` garde le compare des ratios historiques. Chaque cible exécute une interruption matérielle unique par lancement (NMI NES, IRQ1 VDC PCE, NMI SNES), l'entrée du gestionnaire fait `TAX` depuis A=K, puis trois charges distinctes de boucle : `ram_compute` (lecture/écriture RAM et calcul sans appel), `calls_branches` (JSR/RTS, saut conditionnel pris et branche non prise), `hw_interrupts` (lectures/écritures de registres matériels dans le gestionnaire d'interruption ; sur NES écriture OAMDATA et registres PPU/APU, sur PCE lecture statut/pad et écriture VDC data, sur SNES lecture $4210/$4212/$2140 et écriture INIDISP). Les tailles de boucle vérifiées par couverture sont 8/11/10 (NES), 8/11/7 (PCE), 8/11/8 (SNES) instructions. Des niveaux K=32, 64, 128 (N/2N/4N) sont exécutés sur le même binaire, sans reconstruction par K ; le budget de cycles est calibré par recherche dichotomique sur le PC de retour au `main` avec l'interpréteur, puis les instructions hôte sont mesurées par `perf stat -e instructions:u` (5 répétitions alternées des modes et des K, 3 répétitions du lancement à budget nul, soustraites par binaire et par K). La vérification de couverture provient d'une graine interpréteur qui exécute huit tours par interruption : le rapport `somme des hits de la boucle / max de hits par instruction` donne exactement la taille de boucle attendue (8/11/10, 8/11/7, 8/11/8). Les empreintes (registres, RAM, plus OAM/PPU sur NES, WRAM/VDC sur PCE, WRAM/PPU sur SNES) sont comparées entre interpréteur, fidèle et portage pour chaque K. La sortie de mesure est silencieuse (`q`) pour ne pas inclure le coût de formatage des empreintes dans les compteurs.

**Étape 3 — ratios N/2N/4N, témoin et candidat (même binaire), fidèle et portage.** Les ratios viennent des médianes nettes : (H(2N)−H(N))/Δinvités et (H(4N)−H(2N))/Δinvités, avec Δinvités=(K2−K1)×taille de boucle ; la linéarité est le rapport des deux ratios.

| Cible | Charge | Mode | Taille boucle | N→2N | 2N→4N | Linéarité 4N/2N | Statut |
|---|---|---|---:|---:|---:|---:|---|
| nes | ram_compute | interp | 8 | 58.6211 | 58.6289 | 1.0001 | retenu |
| nes | ram_compute | faithful | 8 | 1.2344 | 1.2500 | 1.0127 | retenu |
| nes | ram_compute | port | 8 | 0.6133 | 0.6309 | 1.0287 | retenu |
| nes | calls_branches | interp | 11 | 54.5256 | 54.5455 | 1.0004 | retenu |
| nes | calls_branches | faithful | 11 | 23.7898 | 23.8210 | 1.0013 | retenu |
| nes | calls_branches | port | 11 | 20.8011 | 20.8153 | 1.0007 | retenu |
| nes | hw_interrupts | interp | 10 | 80.0969 | 80.1000 | 1.0000 | retenu |
| nes | hw_interrupts | faithful | 10 | 11.8875 | 11.9062 | 1.0016 | retenu |
| nes | hw_interrupts | port | 10 | 2.7000 | 2.7031 | 1.0012 | écarté : état invité différent (port $4016/$2004), transmis à 6502-1b |
| pce | ram_compute | interp | 8 | 50.8789 | 50.8887 | 1.0002 | retenu |
| pce | ram_compute | faithful | 8 | 6.3789 | 6.3867 | 1.0012 | retenu |
| pce | ram_compute | port | 8 | 5.5000 | 5.5078 | 1.0014 | retenu |
| pce | calls_branches | interp | 11 | 47.4744 | 47.4460 | 0.9994 | retenu |
| pce | calls_branches | faithful | 11 | 28.8381 | 28.8068 | 0.9989 | retenu |
| pce | calls_branches | port | 11 | 26.8324 | 26.8111 | 0.9992 | retenu |
| pce | hw_interrupts | interp | 7 | 73.1384 | 73.1429 | 1.0001 | retenu |
| pce | hw_interrupts | faithful | 7 | 22.7188 | 22.7143 | 0.9998 | retenu |
| pce | hw_interrupts | port | 7 | 11.2812 | 11.2812 | 1.0000 | retenu |
| snes | ram_compute | interp | 8 | 708.6211 | 708.6621 | 1.0001 | retenu |
| snes | ram_compute | faithful | 8 | 21.6055 | 21.6641 | 1.0027 | retenu |
| snes | ram_compute | port | 8 | 21.6172 | 21.6621 | 1.0021 | retenu |
| snes | calls_branches | interp | 11 | 748.1761 | 748.1790 | 1.0000 | retenu |
| snes | calls_branches | faithful | 11 | 120.3665 | 120.3537 | 0.9999 | retenu |
| snes | calls_branches | port | 11 | 65.0028 | 64.9929 | 0.9998 | retenu |
| snes | hw_interrupts | interp | 8 | 1013.5195 | 1013.1328 | 0.9996 | retenu |
| snes | hw_interrupts | faithful | 8 | 268.2852 | 267.8789 | 0.9985 | retenu |
| snes | hw_interrupts | port | 8 | 268.4023 | 268.0059 | 0.9985 | retenu |

**Valeurs brutes, dispersions et empreintes** (actif = lancement mesuré au budget calibré ; base = même binaire à budget nul ; les listes sont les répétitions brutes ; `spread` est max−min de l'actif) :

| Cible | Charge | Mode | K | Invités actifs | Actif brut (5) | Base brut (3) | Net médian | Spread actif | Empreinte | Cycles | Statut |
|---|---|---|---:|---:|---|---|---:|---:|---|---:|---|
| nes | ram_compute | interp | 32 | 256 | 199988, 199991, 199991, 199989, 199989 | 184823, 184824, 184824 | 15165 | 3 | b3f6409a | 750 | ok |
| nes | ram_compute | interp | 64 | 512 | 214998, 214998, 214998, 214999, 214999 | 184826, 184827, 184822 | 30172 | 1 | f699359a | 1486 | ok |
| nes | ram_compute | interp | 128 | 1024 | 245014, 245014, 245013, 245014, 245013 | 184823, 184825, 184824 | 60190 | 1 | 7c04d81a | 2958 | ok |
| nes | ram_compute | faithful | 32 | 256 | 187308, 187310, 187310, 187308, 187310 | 186816, 186815, 186818 | 494 | 2 | b3f6409a | 750 | ok |
| nes | ram_compute | faithful | 64 | 512 | 187630, 187627, 187627, 187628, 187629 | 186818, 186815, 186818 | 810 | 3 | f699359a | 1486 | ok |
| nes | ram_compute | faithful | 128 | 1024 | 188267, 188268, 188294, 188265, 188266 | 186817, 186817, 186817 | 1450 | 29 | 7c04d81a | 2958 | ok |
| nes | ram_compute | port | 32 | 256 | 187188, 187191, 187189, 187191, 187207 | 186827, 186826, 186825 | 365 | 19 | b3f6409a | 751 | ok |
| nes | ram_compute | port | 64 | 512 | 187348, 187350, 187349, 187349, 187350 | 186827, 186827, 186827 | 522 | 2 | f699359a | 1486 | ok |
| nes | ram_compute | port | 128 | 1024 | 187669, 187670, 187670, 187669, 187670 | 186825, 186826, 186825 | 845 | 1 | 7c04d81a | 2959 | ok |
| nes | calls_branches | interp | 32 | 352 | 204206, 204203, 204205, 204205, 204206 | 184848, 184845, 184847 | 19358 | 3 | 596f1bd1 | 1198 | ok |
| nes | calls_branches | interp | 64 | 704 | 223399, 223399, 223400, 223401, 223397 | 184848, 184849, 184846 | 38551 | 4 | 4dcff871 | 2382 | ok |
| nes | calls_branches | interp | 128 | 1408 | 261798, 261799, 261798, 261796, 261799 | 184847, 184847, 184846 | 76951 | 3 | 590bc631 | 4750 | ok |
| nes | calls_branches | faithful | 32 | 352 | 195313, 195339, 195311, 195311, 195312 | 186835, 186836, 186835 | 8477 | 28 | 596f1bd1 | 1198 | ok |
| nes | calls_branches | faithful | 64 | 704 | 203690, 203691, 203691, 203688, 203690 | 186836, 186839, 186866 | 16851 | 3 | 4dcff871 | 2382 | ok |
| nes | calls_branches | faithful | 128 | 1408 | 220455, 220458, 220456, 220457, 220459 | 186835, 186836, 186836 | 33621 | 4 | 590bc631 | 4750 | ok |
| nes | calls_branches | port | 32 | 352 | 194305, 194302, 194304, 194303, 194304 | 186837, 186837, 186836 | 7467 | 3 | 596f1bd1 | 1198 | ok |
| nes | calls_branches | port | 64 | 704 | 201625, 201626, 201625, 201624, 201625 | 186836, 186836, 186837 | 14789 | 2 | 4dcff871 | 2383 | ok |
| nes | calls_branches | port | 128 | 1408 | 216280, 216281, 216280, 216279, 216281 | 186837, 186838, 186837 | 29443 | 2 | 590bc631 | 4750 | ok |
| nes | hw_interrupts | interp | 32 | 320 | 210689, 210689, 210689, 210687, 210689 | 184825, 184826, 184823 | 25864 | 2 | 26efaae3 | 1102 | ok |
| nes | hw_interrupts | interp | 64 | 640 | 236320, 236320, 236323, 236321, 236320 | 184825, 184825, 184825 | 51495 | 3 | 3e22a4a3 | 2190 | ok |
| nes | hw_interrupts | interp | 128 | 1280 | 287584, 287582, 287583, 287582, 287585 | 184824, 184825, 184822 | 102759 | 3 | 411a34a3 | 4366 | ok |
| nes | hw_interrupts | faithful | 32 | 320 | 190852, 190852, 190853, 190852, 190852 | 186817, 186819, 186817 | 4035 | 1 | 26efaae3 | 1102 | ok |
| nes | hw_interrupts | faithful | 64 | 640 | 194658, 194661, 194658, 194659, 194660 | 186820, 186833, 186816 | 7839 | 3 | 3e22a4a3 | 2190 | ok |
| nes | hw_interrupts | faithful | 128 | 1280 | 202276, 202275, 202274, 202274, 202276 | 186818, 186816, 186815 | 15459 | 2 | 411a34a3 | 4366 | ok |
| nes | hw_interrupts | port | 32 | 320 | 187945, 187945, 187943, 187943, 187946 | 186827, 186829, 186829 | 1116 | 3 | 25aebc63 | 1102 | écarté |
| nes | hw_interrupts | port | 64 | 640 | 188809, 188807, 188807, 188807, 188808 | 186827, 186827, 186843 | 1980 | 2 | 3f639323 | 2191 | écarté |
| nes | hw_interrupts | port | 128 | 1280 | 190536, 190536, 190536, 190535, 190563 | 186826, 186826, 186825 | 3710 | 28 | 425b2323 | 4366 | écarté |
| pce | ram_compute | interp | 32 | 256 | 213657, 213640, 213640, 213641, 213640 | 200333, 200333, 200333 | 13307 | 17 | 1884cd58 | 917 | ok |
| pce | ram_compute | interp | 64 | 512 | 226663, 226663, 226664, 226664, 226664 | 200334, 200332, 200332 | 26332 | 1 | 631bc518 | 1813 | ok |
| pce | ram_compute | interp | 128 | 1024 | 252717, 252720, 252719, 252717, 252718 | 200330, 200331, 200331 | 52387 | 3 | 93e66f58 | 3605 | ok |
| pce | ram_compute | faithful | 32 | 256 | 202184, 202184, 202184, 202182, 202184 | 200299, 200296, 200298 | 1886 | 2 | 1884cd58 | 917 | ok |
| pce | ram_compute | faithful | 64 | 512 | 203819, 203815, 203815, 203815, 203815 | 200296, 200326, 200296 | 3519 | 4 | 631bc518 | 1813 | ok |
| pce | ram_compute | faithful | 128 | 1024 | 207084, 207083, 207085, 207085, 207082 | 200296, 200295, 200294 | 6789 | 3 | 93e66f58 | 3605 | ok |
| pce | ram_compute | port | 32 | 256 | 202040, 202040, 202040, 202040, 202042 | 200298, 200300, 200299 | 1741 | 2 | 1884cd58 | 920 | ok |
| pce | ram_compute | port | 64 | 512 | 203446, 203448, 203447, 203448, 203450 | 200299, 200299, 200299 | 3149 | 4 | 631bc518 | 1816 | ok |
| pce | ram_compute | port | 128 | 1024 | 206269, 206269, 206269, 206268, 206269 | 200297, 200300, 200300 | 5969 | 1 | 93e66f58 | 3608 | ok |
| pce | calls_branches | interp | 32 | 352 | 217344, 217344, 217345, 217342, 217344 | 200356, 200358, 200359 | 16986 | 3 | 35b9142d | 1429 | ok |
| pce | calls_branches | interp | 64 | 704 | 234054, 234051, 234054, 234054, 234055 | 200357, 200356, 200357 | 33697 | 4 | 474da44d | 2837 | ok |
| pce | calls_branches | interp | 128 | 1408 | 267472, 267452, 267455, 267455, 267453 | 200353, 200358, 200356 | 67099 | 20 | 949fa20d | 5653 | ok |
| pce | calls_branches | faithful | 32 | 352 | 210640, 210667, 210639, 210640, 210639 | 200321, 200323, 200321 | 10319 | 28 | 35b9142d | 1429 | ok |
| pce | calls_branches | faithful | 64 | 704 | 220791, 220790, 220791, 220788, 220790 | 200320, 200318, 200321 | 20470 | 3 | 474da44d | 2837 | ok |
| pce | calls_branches | faithful | 128 | 1408 | 241069, 241072, 241073, 241069, 241070 | 200320, 200321, 200318 | 40750 | 4 | 949fa20d | 5653 | ok |
| pce | calls_branches | port | 32 | 352 | 209994, 209993, 209990, 209994, 210021 | 200324, 200324, 200323 | 9670 | 31 | 35b9142d | 1432 | ok |
| pce | calls_branches | port | 64 | 704 | 219440, 219437, 219439, 219441, 219438 | 200324, 200324, 200324 | 19115 | 4 | 474da44d | 2840 | ok |
| pce | calls_branches | port | 128 | 1408 | 238313, 238312, 238314, 238312, 238311 | 200323, 200322, 200322 | 37990 | 3 | 949fa20d | 5656 | ok |
| pce | hw_interrupts | interp | 32 | 224 | 217158, 217158, 217157, 217157, 217172 | 200332, 200347, 200331 | 16826 | 15 | ed686fe1 | 1085 | ok |
| pce | hw_interrupts | interp | 64 | 448 | 233542, 233541, 233540, 233540, 233542 | 200332, 200331, 200333 | 33209 | 2 | deec3561 | 2141 | ok |
| pce | hw_interrupts | interp | 128 | 896 | 266310, 266308, 266308, 266307, 266309 | 200334, 200329, 200331 | 65977 | 3 | 54e191e1 | 4253 | ok |
| pce | hw_interrupts | faithful | 32 | 224 | 205689, 205690, 205692, 205691, 205692 | 200296, 200298, 200298 | 5393 | 3 | ed686fe1 | 1085 | ok |
| pce | hw_interrupts | faithful | 64 | 448 | 210780, 210779, 210779, 210778, 210780 | 200297, 200297, 200297 | 10482 | 2 | deec3561 | 2141 | ok |
| pce | hw_interrupts | faithful | 128 | 896 | 220953, 220955, 220968, 220951, 220954 | 200293, 200296, 200296 | 20658 | 17 | 54e191e1 | 4253 | ok |
| pce | hw_interrupts | port | 32 | 224 | 203177, 203178, 203178, 203177, 203178 | 200299, 200299, 200300 | 2879 | 1 | ed686fe1 | 1088 | ok |
| pce | hw_interrupts | port | 64 | 448 | 205706, 205721, 205721, 205707, 205705 | 200301, 200301, 200299 | 5406 | 16 | deec3561 | 2144 | ok |
| pce | hw_interrupts | port | 128 | 896 | 210759, 210759, 210759, 210758, 210762 | 200299, 200299, 200299 | 10460 | 4 | 54e191e1 | 4256 | ok |
| snes | ram_compute | interp | 32 | 256 | 1252398, 1252397, 1252397, 1252401, 1252397 | 1071373, 1071373, 1071373 | 181024 | 4 | 6b495b1c | 957 | ok |
| snes | ram_compute | interp | 64 | 512 | 1433803, 1433805, 1433804, 1433804, 1433807 | 1071373, 1071372, 1071374 | 362431 | 4 | e033f81c | 1896 | ok |
| snes | ram_compute | interp | 128 | 1024 | 1796638, 1796637, 1796639, 1796638, 1796640 | 1071375, 1071372, 1071372 | 725266 | 3 | 32562e5c | 3773 | ok |
| snes | ram_compute | faithful | 32 | 256 | 1080096, 1080096, 1080096, 1080095, 1080096 | 1073201, 1073198, 1073203 | 6895 | 1 | 6b495b1c | 957 | ok |
| snes | ram_compute | faithful | 64 | 512 | 1085629, 1085632, 1085630, 1085628, 1085629 | 1073205, 1073202, 1073203 | 12426 | 4 | e033f81c | 1896 | ok |
| snes | ram_compute | faithful | 128 | 1024 | 1096719, 1096718, 1096717, 1096717, 1096717 | 1073200, 1073199, 1073199 | 23518 | 2 | 32562e5c | 3773 | ok |
| snes | ram_compute | port | 32 | 256 | 1080091, 1080089, 1080091, 1080090, 1080088 | 1073202, 1073202, 1073201 | 6888 | 3 | 6b495b1c | 957 | ok |
| snes | ram_compute | port | 64 | 512 | 1085624, 1085624, 1085624, 1085623, 1085624 | 1073201, 1073202, 1073203 | 12422 | 1 | e033f81c | 1896 | ok |
| snes | ram_compute | port | 128 | 1024 | 1096716, 1096710, 1096712, 1096712, 1096712 | 1073198, 1073199, 1073203 | 23513 | 6 | 32562e5c | 3773 | ok |
| snes | calls_branches | interp | 32 | 352 | 1334440, 1334442, 1334444, 1334445, 1334442 | 1071397, 1071397, 1071395 | 263045 | 5 | 159b64e2 | 1491 | ok |
| snes | calls_branches | interp | 64 | 704 | 1597802, 1597805, 1597800, 1597799, 1597803 | 1071399, 1071397, 1071399 | 526403 | 6 | aa77e582 | 2963 | ok |
| snes | calls_branches | interp | 128 | 1408 | 2124517, 2124518, 2124513, 2124517, 2124514 | 1071396, 1071400, 1071394 | 1053121 | 5 | 2ad24f42 | 5907 | ok |
| snes | calls_branches | faithful | 32 | 352 | 1119578, 1119576, 1119578, 1119579, 1119580 | 1073225, 1073225, 1073225 | 46353 | 4 | 159b64e2 | 1491 | ok |
| snes | calls_branches | faithful | 64 | 704 | 1161948, 1161949, 1161947, 1161946, 1161945 | 1073224, 1073225, 1073225 | 88722 | 4 | aa77e582 | 2963 | ok |
| snes | calls_branches | faithful | 128 | 1408 | 1246675, 1246675, 1246675, 1246676, 1246676 | 1073221, 1073224, 1073224 | 173451 | 1 | 2ad24f42 | 5907 | ok |
| snes | calls_branches | port | 32 | 352 | 1100271, 1100274, 1100272, 1100273, 1100275 | 1073226, 1073226, 1073224 | 27047 | 4 | 159b64e2 | 1491 | ok |
| snes | calls_branches | port | 64 | 704 | 1123151, 1123155, 1123156, 1123152, 1123155 | 1073227, 1073228, 1073227 | 49928 | 5 | aa77e582 | 2963 | ok |
| snes | calls_branches | port | 128 | 1408 | 1168911, 1168909, 1168906, 1168907, 1168910 | 1073227, 1073226, 1073223 | 95683 | 5 | 2ad24f42 | 5907 | ok |
| snes | hw_interrupts | interp | 32 | 256 | 1333034, 1333034, 1333032, 1333031, 1333057 | 1071373, 1071375, 1071373 | 261661 | 26 | de099763 | 1181 | ok |
| snes | hw_interrupts | interp | 64 | 512 | 1592496, 1592495, 1592494, 1592496, 1592495 | 1071373, 1071372, 1071375 | 521122 | 2 | a525dca3 | 2344 | ok |
| snes | hw_interrupts | interp | 128 | 1024 | 2111218, 2111217, 2111218, 2111216, 2111218 | 1071372, 1071374, 1071370 | 1039846 | 2 | 44239f23 | 4669 | ok |
| snes | hw_interrupts | faithful | 32 | 256 | 1145736, 1145739, 1145736, 1145736, 1145736 | 1073203, 1073200, 1073203 | 72533 | 3 | de099763 | 1181 | ok |
| snes | hw_interrupts | faithful | 64 | 512 | 1214413, 1214416, 1214415, 1214415, 1214416 | 1073199, 1073201, 1073202 | 141214 | 3 | a525dca3 | 2344 | ok |
| snes | hw_interrupts | faithful | 128 | 1024 | 1351569, 1351570, 1351569, 1351571, 1351572 | 1073200, 1073202, 1073228 | 278368 | 3 | 44239f23 | 4669 | ok |
| snes | hw_interrupts | port | 32 | 256 | 1145762, 1145779, 1145764, 1145762, 1145765 | 1073202, 1073201, 1073201 | 72563 | 17 | de099763 | 1181 | ok |
| snes | hw_interrupts | port | 64 | 512 | 1214476, 1214474, 1214472, 1214477, 1214475 | 1073201, 1073200, 1073202 | 141274 | 5 | a525dca3 | 2344 | ok |
| snes | hw_interrupts | port | 128 | 1024 | 1351692, 1351694, 1351693, 1351691, 1351691 | 1073200, 1073198, 1073199 | 278493 | 3 | 44239f23 | 4669 | ok |

**Scénario écarté et signalé pour 6502-1b.** Tous les scénarios retenus ont une empreinte identique entre interpréteur, fidèle et portage et une linéarité comprise entre 0,98 et 1,03. Le seul scénario dont l'état invité diffère est `nes/hw_interrupts/port` : les empreintes port (`25aebc63`, `3f639323`, `425b2323`) diffèrent de l'interpréteur/fidèle (`26efaae3`, `3e22a4a3`, `411a34a3`) pour K=32/64/128. La lecture `$4016` du port (`nes_gen_port_io_rd` dans `nes_gen.h`) ne renvoie que le bit 0 alors que le fidèle renvoie `0x40 | bit` (bus ouvert) ; l'octet écrit dans OAMDATA diffère donc. Ses ratios observés (2,7000 ; 2,7031 ; linéarité 1,0012) sont écartés et transmis à 6502-1b ; seuls les ratios interpréteur (80,10) et fidèle (11,89) de cette charge NES restent retenus. Aucun autre scénario n'est écarté. Les scénarios à travail invité différent sont exclus par le contrôle d'empreinte et signalés ici plutôt que publiés comme gains.

**Profil SPC700 et DSP sur trames complètes.** Un cartouche SNES synthétique (aucune ROM ni BIOS) charge par le protocole IPL un programme SPC700 dans l'APU via les ports CPU, puis exécute 60 trames complètes (`--no-render`, son actif) avec trois variantes de code CPU identique : `idle` (SPC en `SLEEP`, DSP inactif), `spc` (boucle SPC active, aucun registre DSP touché, DSP en chemin inactif), `dsp` (boucle SPC active, 8 voix BRR/ADSR, écho et FLG actifs). Les résultats bruts (instructions/cycles par lancement, base à 0 trame soustraite ; 5 répétitions pour 60 trames, 3 pour la base) sont :

| Variante | Base instr. (3) | 60 trames instr. (5) | Net instr. | Net cycles | Instr/trame | Cycles/trame (instables) |
|---|---:|---|---:|---:|---:|---:|
| `idle` | 2924313, 2924311, 2924110 / méd 2924311 | 123645638, 123645629, 123645568, 123645633, 123645430 / méd 123645629 | 120721318 | 35597735 | 2012022 | 593296 |
| `spc` | 2924365, 2924338, 2924259 / méd 2924338 | 170092630, 170092467, 170092593, 170092669, 170092675 / méd 170092630 | 167168292 | 48411009 | 2786138 | 806850 |
| `dsp` | 2924159, 2924379, 2924362 / méd 2924362 | 273134595, 273134614, 273134649, 273134521, 273134632 / méd 273134614 | 270210252 | 107336656 | 4503504 | 1788944 |

Par différence : SPC700 seul = `spc − idle` = 46446974 instructions (774116/trame) et 12813274 cycles (213555/trame) ; DSP seul = `dsp − spc` = 103041960 instructions (1717366/trame) et 58925647 cycles (982094/trame). Soit environ 31.1 % du surcoût APU pour le SPC700 et 68.9 % pour le DSP ; le baseline CPU/trame (idle) est 2012022 instructions. Les médianes de cycles sont bruitées par la charge machine (les instructions sont stables à moins de 0,1 %) ; les valeurs brutes sont conservées dans `tmp/6502-1a/apu_profile/profile_results.json`. `perf record -e cycles:u -F 2000` sur `dsp` (600 trames, 680 échantillons) attribue 35,45 % à `snes_dsp_clock`, 9,89 % à `voice_left.constprop.0`, 9,42 % à `voice_level.constprop.0` et 0,75 % à `echo_write.constprop.0` (DSP ≈ 55,5 %), 9,56 % à `smp_step.lto_priv.0`, 8,53 % à `smp_cycle_tick.lto_priv.0` et 7,40 % à `smp_run_master.lto_priv.0` (SPC700 ≈ 25,5 %), le reste étant le CPU 65816 et la trame (`snes_run` 5,60 %, `run_frame` 4,91 %, `snes_self_branch_step` 3,55 %, etc.). Le script de profil est archivé dans `tmp/6502-1a/profile_apu.py` ; il est synthétique et sans corpus externe.

**Commandes exécutées.** Depuis `/run/media/m/Windows/nights/ds/r6502/memscan`, avec `TMPDIR=/run/media/m/Windows/nights/ds/r6502/tmp`, `CMAKE_BUILD_PARALLEL_LEVEL=1`, `SDL_AUDIODRIVER=dummy`, `SDL_VIDEODRIVER=dummy` et l'enveloppe `systemd-run --user --scope -q --slice=claude.slice nice` sur chaque compilation/lancement mesuré :

```bash
# 1. script du plan (m0boy b54d0a91, deepeel 2015d247)
systemd-run --user --scope -q --slice=claude.slice nice ./../tmp/6502-1a/repro_witness.sh
# 2. témoin/candidat, trois cibles, fidèle + portage + N/2N/4N
M0BOY_DIR=/run/media/m/Windows/nights/ds/r6502/m0boy \
  systemd-run --user --scope -q --slice=claude.slice nice python3 tests/bench_platforms.py \
  --deepeel /run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ/dp/deepeel \
  --m0recomp /run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ/build/bin/m0recomp \
  --work /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/witness_run --n2n4n nes pce snes
# 3. remesure NES/PCE avec le mode silencieux q (valeurs brutes du journal)
M0RECOMP=/run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ/build/bin/m0recomp \
  systemd-run --user --scope -q --slice=claude.slice nice python3 ../m0boy/tests/6502_bench.py nes \
  /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/final_nes --n2n4n \
  --json /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/final_nes/n2n4n.json
M0RECOMP=/run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ/build/bin/m0recomp \
  systemd-run --user --scope -q --slice=claude.slice nice python3 ../m0boy/tests/6502_bench.py pce \
  /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/final_pce --n2n4n \
  --json /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/final_pce/n2n4n.json
# 4. profil SPC700/DSP sur 60 trames complètes et rapport par symboles
systemd-run --user --scope -q --slice=claude.slice nice python3 \
  /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/profile_apu.py
cd /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/apu_profile && \
  systemd-run --user --scope -q --slice=claude.slice nice perf record -o dsp.perf \
  -e cycles:u -F 2000 -- ./dsp_proj/build/prof_host --frames 600 --no-render
# 5. contrôle des références existantes
systemd-run --user --scope -q --slice=claude.slice nice python3 tests/bench_platforms.py \
  --deepeel /run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ/dp/deepeel \
  --m0recomp /run/media/m/Windows/nights/ds/r6502/tmp/tmp.YfgQ7sQLAQ/build/bin/m0recomp \
  --work /run/media/m/Windows/nights/ds/r6502/tmp/6502-1a/check_run \
  --check tests/bench_reference.json nes pce snes
```

**Tests et contrôles.** Le script du témoin et `test_one_translator.py` (10 processeurs) sont verts. `python3 memscan/tests/bench_platforms.py --check tests/bench_reference.json nes pce snes` avec le binaire témoin et le script étendu a réussi (NES 8.53/62.99, PCE 21.26/55.47, SNES 79.52/831.68 ; aucune régression).  Les `ctest` deepeel/m0boy complets n'ont pas été relancés en 1a (aucun fichier du noyau ou du compilateur modifié). Les scénarios système complets à 600 trames avec mesure ms/trame, replis, recherches et taille de code du tableau de critères n'ont pas été mesurés ici ; ils restent pour 6502-1b/1c et les étapes suivantes.

### 28 décembre 2026 — 6502-1b : dépassements SNES et bus ouvert `$4016` du portage NES

**Révisions, binaires et conditions.** Le témoin SNES reste m0boy `b54d0a91b9223f400066d07228ada538564cbfe7`, binaire `m0recomp` SHA-256 `177e11579b9b093ba74caceb2893e40647c83426873a9f2f052b75ab954823f0` (construction 1a dans `tmp/tmp.YfgQ7sQLAQ/build`). La branche `ds-6502-1228` avait avancé depuis 1a : la tête avant ce travail était `d542f065` et le commit des bancs de 1a est `7b3ead9f` dans cet historique (le Journal de 1a citait `d46964d1`, absent de ce worktree) ; le code SNES courant contenait déjà `f3bcaa90` (appels directs JSR/JSL et table de division par six). Le correctif de 1b est le commit m0boy `ac5d8892`, `m0recomp` SHA-256 `426baf536dc217e1c0e68cdc0375cda9f117a2e5e659c6bd1704770caf1187cf` ; le binaire deepeel témoin de 1a (`7485a72f…`) a servi à produire la couverture du banc SNES. Pour `desync syncpoints`, la cible `desync` seule a été reconstruite depuis `memscan` courant (SHA-256 `fa4f7a45b324003181519eff31ec906ca7769485b3360b18ee3cd6eb8853d67f`) ; le binaire `deepeel` complet courant n'a pas été reconstruit ici. Les unités de compilation ont été lancées en série (`-j1`, `CMAKE_BUILD_PARALLEL_LEVEL=1`) sous `TMPDIR=/run/media/m/Windows/nights/ds/r6502/tmp`, `SDL_AUDIODRIVER=dummy`, `SDL_VIDEODRIVER=dummy`, en attendant qu'au plus un autre `cc1`/`cc1plus` soit actif avant chaque compilation, avec l'enveloppe `systemd-run --user --scope -q --slice=claude.slice nice`. Les bancs gardent GCC 16.2.1, `-O3`, LTO (`-flto=auto -fno-fat-lto-objects`) et `-march=x86-64-v3` sur AMD Ryzen 7 PRO 6850H ; les nombres sont des observations d'outil sur fixtures synthétiques, pas des mesures matérielles.

**Reproduction du témoin SNES.** Sur le banc CPU-only SNES (boucle de 10 instructions avec RAM et JSR/RTS, 32 Kio LoROM synthétique), le témoin `b54d0a91` donne à 2 000 000 cycles interpréteur et fidèle `cycles=2000001 pc=800e hash=32659bf8` ; à 20 000 000 cycles, l'interpréteur s'arrête à `cycles=20000000 pc=8010 hash=0d5aba62`, le fidèle rapide à `cycles=20000011 pc=801c hash=38a3bc85` (dépassement de 11 cycles, comme au premier audit), tandis que le même témoin généré avec `--meta-precise` s'arrête exactement à `cycles=20000000 pc=8010 hash=0d5aba62`. La sortie complète et l'état complet du harnais de balayage donnent, à 20 000 000 cycles, interpréteur `a=00cf x=0000 y=0000 s=1f00 d=0000 p=f0 k=00 dbr=00 e=0 slow=2 mdr=6c nmi=0 irq=0` et fidèle témoin `cycles=20000011 pc=801c slow=6 mdr=14 s=1efe hash=bff6cefb`. La capture et les journaux de `syncpoints` sont conservés dans `tmp/6502-1b/reference/` ; le correctif ramène le fidèle rapide et le précis à `cycles=20000000 pc=8010 slow=2 mdr=6c`, empreinte d'état `e81e9730`, `hash` du banc `0d5aba62` identique.

**Causes et correctifs.**
1. **Marge trop courte en mode rapide.** Le mode rapide ne contrôle l'échéance qu'aux étiquettes de région, mais `region_margin` ne valait que le coût maximal d'**une** instruction. À 20 000 000 cycles, l'échéance expirait à l'instruction EOR `$10` (PC d'arrêt `$8010`) puis la région exécutait encore STA `$11` et JSR (`+11` cycles, écriture de pile) avant le contrôle suivant à `$801C`. Le même défaut faisait traverser des événements de bus : sur la fixture `timing` de `test_snes_e2e.py` (HDMA et lectures `$4212/$2140`), le mode rapide divergeait de l'interpréteur (`cycles=1777605 pc=8025 run_hash=d62b6d28` contre `cycles=1777840 pc=8028 run_hash=064cd29b`, octets WRAM `$10-$13` différents) alors que le précis concordait. `emitter.cpp` calcule maintenant, hors mode précis, la marge d'une région comme le maximum de la somme des `max_cost` des segments entre deux étiquettes (contrôles), ce qui réserve toute la course avant le prochain contrôle et les événements de ligne/HDMA/refresh.
2. **Spin BRA vers lui-même.** Le code généré pour `BRA *` (`$80 $FE`) émettait `SNES_FETCH` (récupération de l'octet d'opérande) avant `SNES_SPIN`, qui facture déjà cette récupération à chaque tour : quatre horloges maître en trop à l'entrée dans la boucle d'attente. Sur le scénario audio SPC700/DSP de 30 trames, le précis et le rapide finissaient à `cycles=1786833 run_hash=cf13f409` contre `cycles=1786832 run_hash=6338bf46` pour l'interpréteur (mêmes images et même son). Le `SNES_FETCH` est supprimé pour `BRA` vers lui-même comme pour `JMP` vers lui-même ; précis et rapide donnent maintenant `cycles=1786832 pc=80c6 run_hash=6338bf46 image_hash=e5c51dc5 audio_hash=30a3d65d`, WAV identique et non silencieux.
3. **Portage NES `$4016`/`$4017`.** `nes_gen_port_io_rd` ne renvoyait que D0 ; `nes_bus_read` renvoie `$40 | bit` (ou `$41` après le huitième octet). La fonction rend maintenant les mêmes octets, ce qui corrige les empreintes de `nes/hw_interrupts/port`.

**Contrôles et mesures après correctif.**
- `test_snes_deadline.py` (nouveau, ctest `snes_deadline`) : balayage des échéances 1..600 cycles, puis 2 000 000 et 20 000 000, pour les modes précis et rapide, en comparant l'état machine complet (registres complets, `slow`, bus/MDR, WRAM, PPU/APU, IRQ, cycles et PC d'arrêt) à l'interpréteur : `mismatches=0` partout pour les deux modes.
- `test_snes_audio.py` (nouveau, ctest `snes_audio`) : scénario système SPC700/DSP à 30 trames, précis et rapide ; sortie complète égale à `--interp` sans filtrage, WAV identique et non silencieux (`audio_hash=30a3d65d`).
- `test_snes_e2e.py` (ctest `snes_native_end_to_end`) : les comparaisons ne filtrent plus `cycles` ni `run_hash` ; la fixture `timing` tourne en précis et en rapide et compare aussi le mode rapide ; vert (`rc=0`).
- `test_nes_port_io.c` (nouveau, ctest `nes_port_io`) : `$4016`/`$4017` strobe, lecture séquentielle des deux manettes, huitième lecture `$41`, `$4015`, et aller-retour latch port/fidèle : `nes port io ok`. `test_snes_runtime` vert ; `test_one_translator.py` : `one translator per processor: 10 processors checked`.
- `6502_bench.py nes --n2n4n` : `nes/hw_interrupts/port` n'est plus exclu, empreintes `26efaae3` (K=32), `3e22a4a3` (K=64), `411a34a3` (K=128) égales à l'interpréteur et au fidèle ; ratios port 2,691 (N→2N) et 2,706 (2N→4N), linéarité 1,006 ; `nes` de base 8,53 / 62,99.
- Banc SNES (LTO, 2 000 000 cycles) : `native=59,44` instructions hôte par instruction invitée, `interp=831,68`, hash d'état identique ; `bench_platforms.py --check tests/bench_reference.json snes` rc=0 (témoin de référence 59,43).
- `desync syncpoints` (SHA-256 `fa4f7a45…`) : la commande signale désormais un point candidat après la fin de la référence comme une divergence, avec le point candidat et le dernier point de la référence ; test `desync/tests/desync_syncpoints.py` vert. Sur le témoin fautif à 20 000 000 cycles : `DIVERGENCE at sync point 805372: candidate at clock 120000072 pc 0801c, after the reference ended at clock 120000002 pc 08010` (dernier point commun `clock 119999854 pc 08015`) ; sur les logs corrigés précis et rapide : `identical: 402690` / `402694 sync points on the reference path`. Sur l'ancien log audio précis défaillant (spin BRA) : `DIVERGENCE at sync point 2090: candidate at clock 231820 pc 080c6`, dernier point commun `clock 231630 pc 080c2`, suite `clock 231646 pc 080c4`, `clock 231662 pc 080c6` ; corrigé : `identical: 62301 sync points on the reference path`. L'hôte SNES expose `--sync-log FICHIER` (crochet `snes_sync_trace`) pour produire ces journaux ; aucun cas propre à une ROM n'est ajouté.
- Captures conservées dans `tmp/6502-1b/reference/` : `witness_reproduction.txt`, `witness_interp_20000000.state`, `witness_fast_20000000.state`, `interp_20000000.state`, `fast_20000000.state`, `precise_20000000.state`, journaux `*.sync`, rapports `desync_*.txt` et `binaries.sha256`.

**Commandes principales.** Depuis `/run/media/m/Windows/nights/ds/r6502`, avec les variables ci-dessus et `M0_WAIT_CC=1` pour les scripts qui attendent le compteur de compilateurs :
```bash
python3 m0boy/tests/test_snes_deadline.py tmp/6502-1b/current-build/bin/m0recomp tmp/6502-1b/deadline_final
python3 m0boy/tests/test_snes_audio.py tmp/6502-1b/current-build/bin/m0recomp tmp/6502-1b/audio_final
python3 m0boy/tests/test_snes_e2e.py tmp/6502-1b/current-build/bin/m0recomp
tmp/6502-1b/current-build/bin/test_nes_port_io
tmp/6502-1b/current-build/bin/test_snes_runtime
M0RECOMP=tmp/6502-1b/current-build/bin/m0recomp python3 m0boy/tests/6502_bench.py nes tmp/6502-1b/nes_final --n2n4n --json tmp/6502-1b/nes_final/n2n4n.json
M0BOY_DIR=$PWD/m0boy python3 memscan/tests/bench_platforms.py --deepeel tmp/tmp.YfgQ7sQLAQ/dp/deepeel --m0recomp tmp/6502-1b/current-build/bin/m0recomp --work tmp/6502-1b/bench_final --check memscan/tests/bench_reference.json snes
tmp/6502-1b/deepeel-build/desync/desync syncpoints tmp/6502-1b/reference/interp_20000000.sync tmp/6502-1b/reference/fast_20000000.sync --context 6
```

**Non fait ou non vérifié.** Les `ctest` complets de m0boy et de deepeel n'ont pas été relancés (seuls les tests nommés ci-dessus et `desync_syncpoints` l'ont été) ; le binaire `deepeel` complet courant et la suite de ses tests n'ont pas été reconstruits/exécutés, seule la cible `desync` l'a été. Les scénarios de jeu réels, BIOS ou 600 trames avec mesure ms/trame, replis, recherches et taille de code restent pour les étapes suivantes. Aucune trace de bus exhaustive n'a été comparée (les empreintes d'état incluent MDR/bus ouvert, WRAM et lignes IRQ ; le fixture audio vérifie le son). Le portage SNES `--snes-port` n'a pas été remesuré sur le banc.

La suite est en tête de ce fichier.

### 29 décembre 2026 — 6502-1c (partie NES) : corpus externe, différentiel et fidélité NES

**Révisions et périmètre.** m0boy `07183d9d` (corpus nestest et table de recherche `nes_gen_lookup`),
`79bb54df` (différentiel aléatoire NROM/UxROM et réduction), `c2951d53` (frontières de région `$2002`,
sprite zéro, NMI, DMA et code RAM) et `4ad8fbfc` (cas matériels NES : délai d'IRQ, détournement NMI, lectures
factices, double écriture RMW, DMC pendant DMA OAM, remise à zéro d'OAMADDR). Aucun changement de code deepeel ;
seule la documentation est modifiée dans memscan. Aucune ROM, aucun corpus ni aucune sortie de jeu n'est
entré dans les dépôts ; `nestest.nes` a servi uniquement sous `tmp/6502-1c/corpus/`. Aucun `push`.

**Commandes.** Depuis `m0boy`, avec `TMPDIR=$PWD/../tmp/6502-1c`, `SDL_AUDIODRIVER=dummy`,
`SDL_VIDEODRIVER=dummy`, `-j2` au plus, sans LTO (`-DM0BOY_LTO=OFF`) et `-DCMAKE_BUILD_TYPE=Release` :

```bash
cmake -S . -B ../tmp/6502-1c/build-m0boy -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DM0BOY_LTO=OFF -DBUILD_TESTS=ON
cmake --build ../tmp/6502-1c/build-m0boy --target m0recomp nes_fidelity_test test_nes_port_io --parallel 2
# sans corpus : Skipped 77
ctest --test-dir ../tmp/6502-1c/build-m0boy -R '^nes_reference_corpus$' --output-on-failure
M0BOY_NES_CORPUS=$PWD/../tmp/6502-1c/corpus/nestest.nes \
  ctest --test-dir ../tmp/6502-1c/build-m0boy \
  -R '^(nes_fidelity|nes_fidelity_boundaries|nes_diff_nrom|nes_diff_uxrom|nes_reference_corpus|nes_port_io|nes_end_to_end|nes_port_end_to_end)$' \
  --output-on-failure
```

**Corpus CPU externe.** `tests/nes_corpus.py`, `tests/nes_cpu_probe.c` et `tests/nes_probe.py` (CTest
`nes_reference_corpus`) lisent `nestest.nes` par `M0BOY_NES_CORPUS` ou `NES_CORPUS` ; sans fichier le test
retourne 77 et CTest l'ignore. La sonde CPU-only compile l'interpréteur, le projet `--meta-precise` et le
projet rapide depuis la couverture v1 produite par l'interpréteur, exécute nestest à partir de `$C000`
(`--pc 0xC000`, 2 trames), vérifie `$02=$03=0` et compare les états CPU/RAM. Résultat avec le corpus externe :
`nes reference corpus nestest: ok` (45 s environ en CTest) ; les appels générés sont réels. Le test a révélé
un bogue de recherche : `nes_gen_lookup` calculait le produit 32 bits alors que la table utilisait le produit
64 bits replié par xor, si bien qu'aucune entrée native n'était jamais trouvée (`dispatch calls=0`). La table
est alignée sur la recherche ; le corpus exécute alors le code natif (appels précis/rapides non nuls).

**Différentiel aléatoire.** `tests/nes_diff.py` (CTests `nes_diff_nrom` graine 1 et `nes_diff_uxrom` graine 2)
génère un programme 6502 à descripteurs à partir d'une graine : ALU et modes d'adressage, appels, tables de
sauts indirects, pile de retour manipulée, boucles bornées, code copié en RAM puis opcode modifié, appels
bancaires UxROM (banques 1 et 2), NMI et IRQ à échéances absolues aléatoires, couverture v1 complète puis
amincie (export des manques par `M0_COVERAGE`, régénération et contrôle zéro manque). Interpréteur, précis
et rapide sont comparés sur l'état CPU/RAM/OAM ; `nes_diff_nrom` et `nes_diff_uxrom` passent (18,33 s chacun)
avec `0` manque restant après régénération. Un écart déclenche une réduction ddmin des descripteurs
(`reduce_case`, validée sur un prédicat synthétique) et imprime graine, descripteurs restants et commande de
reprise ; aucun écart réel n'a été trouvé après la correction de la table de recherche.

**Frontières de région et cas matériels.** `tests/nes_fidelity.py` (CTest `nes_fidelity_boundaries`) construit
six cartouches synthétiques : `$2002` (vblank et loquet `$2006`), sprite zéro (bit 6 puis effacement au
pré-rendu), NMI (4 trames, statut vblank dans le gestionnaire), DMA OAM, code copié en RAM puis modifié
(INC -> DEC), et `hardware_io` (lectures factices `$2002`/`$2007` et double écriture `INC $2004`). Chaque
scénario compare interpréteur, précis et rapide (état CPU/RAM/OAM, RAM et OAM exportées) et vérifie l'effet
documenté ; les six passent (64,38 s). `targets/nes/tests/nes_fidelity_test.c` (CTest `nes_fidelity`, compilé
avec `NES_TRACE=1`) ajoute les cinq cas « à vérifier » : délai d'IRQ après `CLI`/`SEI`/`PLP` selon l'ancien
et le nouveau I, détournement de `BRK`/`IRQ` par une NMI (bit B conservé selon l'instruction), lectures
factices indexées visibles sur `$2002`/`$2007`/`$4015`, écritures ancienne puis nouvelle des RMW sur `$2004`
et le mapper UxROM, vol de cycles DMC pendant le DMA OAM. `nes_fidelity` affiche `0 failure(s)`.

**Résultats bruts de la campagne CTest ciblée (8 tests, 100 %, 223,92 s).** `nes_fidelity` 0,00 s ;
`nes_port_io` 0,00 s ; `nes_reference_corpus` 44,08 s ; `nes_diff_nrom` 18,33 s ; `nes_diff_uxrom` 18,33 s ;
`nes_fidelity_boundaries` 64,38 s ; `nes_port_end_to_end` 14,14 s ; `nes_end_to_end` 64,61 s.
Côté deepeel, la construction ciblée `deepeel` complète ayant été arrêtée pour ne pas compiler les autres
runtimes, seuls `test_nes_cpu`, `test_nes`, `test_nes_jmpind`, `test_nes_mmc3` et `test_parity_golden` ont été
reconstruits et lancés (5/5 verts, 12,82 s ; `parity_golden` 12,50 s). Le binaire `deepeel` n'a pas été
reconstruit ici.

**Écarts et limites.**
- Le modèle DMC ajouté ne rend pas le son DMC et ne planifie le vol de cycles que pendant le DMA OAM
  (`nes_apu_dmc_oam` : 2 cycles par get, table de périodes NESdev) ; le temps DMC hors DMA OAM et la parité
  d'alignement get/put ne sont pas modélisés. `nes_apu_t` gagne les champs DMC correspondants ; le test
  `nes_fidelity_test` vérifie le cas OAM documenté, sans prétendre couvrir la lecture audio DMC.
- Le corpus externe n'est pas dans le dépôt : sans `M0BOY_NES_CORPUS`/`NES_CORPUS`, `nes_reference_corpus`
  reste Skipped (77). `nes_diff_*` sont à une graine chacun en CTest (les graines sont reproductibles via
  `--seed`).
- Les suites complètes `ctest` de m0boy et deepeel n'ont pas été relancées ; seuls les tests NES ciblés
  ci-dessus et, côté deepeel, les tests NES listés à la suite l'ont été. Aucune mesure de performance ni de
  débit n'a été refaite en 1c (travail de tests et de fidélité).
- La partie PCE et SNES de 6502-1c n'est pas faite (vitesse, transfert en bloc et IRQ raster PCE ; IRQ H/V,
  HDMA et échanges SPC700 SNES).

## Journal 6502-1c, PCE et SNES — 29 décembre 2026

Deux CTests m0boy sur cartouches synthétiques : `pce_fidelity` (vitesse `CSL`/`CSH`, transferts `TII`/`TDD`/`TAI`,
IRQ raster à ligne mobile et temporisateur ; interpréteur contre couverture complète et couverture réduite de moitié)
et `snes_fidelity` (IRQ H/V à position mobile, NMI, HDMA, ports APU ; projets précis, rapide et aminci). Le PCE passe
sans correction. Sans `--coverage` le recompilateur PCE ne traduit rien : le test exige du code traduit.

Le SNES divergeait à la trame 65 (IRQ prise une instruction trop tard). Quatre défauts du code natif, tous corrigés
dans `snes_cpu.c`, l’interpréteur de référence restant inchangé :

1. un HDMA qui vole des cycles termine la tranche à une limite physique, que la fenêtre native ignorait ;
2. après l’instruction qui paie le rafraîchissement DRAM, l’interpréteur termine sa tranche ; le code natif continuait ;
3. l’entrée d’interruption facture le rafraîchissement d’après la position sur le bus de l’instruction précédente,
   que le pas unique lancé par le code natif n’avait pas ;
4. quand une IRQ H/V va tomber, l’interpréteur remplace le dernier cycle interne par la lecture de l’opcode suivant :
   la fenêtre native s’arrête désormais au point de comparaison.

`desync syncpoints` situait le premier écart visible, pas sa cause : il a été étendu (lignes `st`, fins de tranche
de l’ordonnanceur, émises par `snes_host --sync-log`). Sur le binaire fautif il signale seul le dépassement au
12ᵉ arrêt, bien avant l’IRQ. Résultat après correction : 341 332 points identiques en 120 trames. Aucune mesure
sur ROM réelle ; ces quatre défauts peuvent avoir touché des jeux exécutés en natif.

## Journal 6502-2a — 29 décembre 2026

Sur UxROM, la dernière banque vue par la fenêtre commutable (`$8000`) était perdue deux fois : deepeel n’écrivait
aucun `@adresse` pour la NES, et `m0recomp` ignorait ces adresses et plaçait toute la dernière banque à `$C000`.
deepeel nomme maintenant les fenêtres des mappers à bancs (`cov_windows = 2`, sans ajouter de suspects) et
`m0recomp` traduit chaque vue nommée. L’export de l’hôte m0boy était déjà correct. CTest `nes_views` : les deux
producteurs nomment `$8100` et `$C100`, la construction depuis la couverture de deepeel n’interprète aucune des deux
et rend le même résultat que `--coverage` (tout interprété). Cartouche synthétique seulement.

## Journal 6502-2b — 29 décembre 2026

`9114d430` est déjà intégré sous `f3bcaa90` : rien à appliquer. Quatre variantes mesurées sur la révision courante
(appels directs neutralisés dans l’émetteur, table de division retirée de `snes_gen.h`, modifications non conservées),
boucle synthétique avec un `JSR` par tour, 20 millions de cycles, harnais CPU de `test_snes_deadline`.

| Variante | Précis : instructions hôte | Précis : durée médiane | Rapide : instructions hôte | Rapide : durée médiane |
|---|---:|---:|---:|---:|
| Aucune | 366,7 M | 26,8 ms | 349,4 M | 25,6 ms |
| Appels directs | 288,6 M (−21 %) | 23,5 ms | 267,7 M (−23 %) | 23,3 ms |
| Table de division | 359,9 M (−2 %) | 25,5 ms | 340,5 M (−3 %) | 25,7 ms |
| Les deux | 280,1 M (−24 %) | 22,7 ms | 257,2 M (−26 %) | 23,8 ms |

Interpréteur : 3 630 M instructions. Les quatre variantes rendent la même empreinte et aucun écart sur les balayages
d’échéances. Les deux transformations restent. Les durées (31 passes) sont bruitées, machine chargée ; le gain de
temps de la table seule n’est pas démontré. Non mesuré : boucle sans appel et retours imprévisibles.

## Journal 6502-3, classement des coûts — 29 décembre 2026

Banc `6502_bench.py` sur la révision courante : NES 8,57 instructions hôte par instruction invitée (interpréteur
64,20), PCE 21,25 (55,47). Ablation textuelle d’un poste dans le code généré, puis recompilation du banc ; ce sont des
bornes hautes, le comportement n’étant pas conservé quand l’empreinte change.

| Poste retiré | NES | PCE | Empreinte conservée |
|---|---:|---:|---|
| sorties de budget après chaque instruction | −46 % | −12 % | non (borne haute) |
| mise à jour N/Z | −8 % | non mesurable (le programme boucle autrement) | non |
| remise à zéro de `T` | — | −0,7 % | oui |
| test de la table mémoire sur page zéro | — | −2 % | oui |

**Correction le même jour.** Les lignes dont l’empreinte n’est pas conservée ne bornent rien : sans les sorties,
le programme exécute un autre travail. Les « −46 % » et « −12 % » sont à écarter.

Amortissement prototypé sur le texte généré (copie sans contrôle quand le budget dépasse le coût total de la suite,
copie actuelle sinon), empreintes identiques : NES −7,2 % (49 des 57 instructions dans 5 suites), PCE −1,7 % (8 sur 60 :
les accès à la page zéro passent par la table mémoire). Décision : non retenu pour l’instant, le code des suites étant
doublé pour ce gain sur une boucle favorable. Ni `T`, ni la page zéro ne valent une transformation. Restent pour clore
6502-3 : sauvegardes, recherches et replis par millier d’instructions, taille du code et temps par trame par cible.

## 6502-3, compteurs — 29 décembre 2026

`6502_bench.py --counters` (callgrind sur le banc CPU sans inlining ; taille du `.text` des fichiers générés ;
meilleur de trois sur 600 trames de l’hôte complet) :

| Cible | Recherches ‰ | Entrées traduites ‰ | Replis ‰ | Code généré | Temps par trame |
|---|---:|---:|---:|---:|---:|
| NES | 0,003 (une seule) | 0,003 | 0 | 4 695 o | 0,097 ms |
| PCE | 56,39 | 56,39 | 0 | 14 039 o | 0,061 ms |

Les registres ne sont sauvegardés qu’aux entrées et sorties du code traduit : le compte d’entrées en tient lieu. Sur
ce programme, la PCE repasse par l’aiguilleur toutes les 18 instructions environ : c’est la forme à enchaîner en
6502-4. 6502-3 est clos sans nouvelle transformation (voir le classement ci-dessus) ; les effets combinés sont donc
sans objet.


## 6502-4, préalable : les sorties de la boucle PCE — 29 décembre 2026

Deux entrées dans le code traduit par tour (`callgrind` : 32 026 et 32 025 appels des deux régions) : le `bne` vers
la région suivante et le `jmp loop` vers la première. Les deux portent un indice (`pce_gen_next`), la recherche se
réduit à une comparaison. Le `rts` reste dans sa région par la reprise gardée déjà en place (`ret:`). Aucun gain à
attendre de ce côté sur ce programme ; une première analyse attribuait à tort une recherche au `rts`. La
généralisation de la formation des régions avec la SNES (points 1 à 3) reste entière.

Validation PCE demandée par 6502-4, au 30 décembre 2026 : `test_pce_e2e.py` (m0boy) passe sur le générateur actuel —
TAM simple, mêmes octets sous deux vues de MPR2 (pages 1 et 3), BSR/RTS, natif égal à l’interpréteur, TAM à deux registres compris (ajouté). Restent :
les cas SNES (REP/SEP, XCE, PLB, passage par `$FFFF`, JSL/RTL).

Cas SNES de 6502-4, validés le 30 décembre 2026 dans `test_snes_e2e.py` (natif égal à l’interpréteur) : `XCE` aller-retour,
même `PC` en A 16 puis 8 bits, `JSL`/`RTL`, `PLB`, lecture indexée qui franchit `$80FFFF`. La validation de 6502-4 est
complète ; restent les points 1 à 3 (généralisation) et la mesure du gain.

## 6502-4, clôture — 30 décembre 2026

`recompiler/include/m0boy/cpu/regions.h` (m0boy) porte la formation des régions, les contrôles de budget du mode
rapide et la numérotation des entrées, pour le 6502/HuC6280 et le 65C816. Le C généré est identique à l’octet près à
celui de l’émetteur précédent (PCE, NES, SNES, six cartouches synthétiques chacune, modes rapide et précis) : le gain
à l’exécution est nul par construction, il s’agit d’une mutualisation.

Spécialisations conservées :

- **Drapeaux vivants** : 6502/HuC6280 seulement. Le 65C816 garde ses drapeaux en variables locales d’une région et
  laisse le compilateur hôte retirer les écritures mortes ; aucun gain mesuré qui justifie une seconde analyse sur des
  largeurs variables.
- **Marges par région** : SNES seulement (le coût d’un accès dépend du bus et de `MEMSEL`).
- **Appels directs et reprises gardées** : déjà présents des deux côtés ; les conventions `JSR`/`BSR` et `JSL`/`RTL`
  et les changements de contexte restent dans les variantes.

## 6502-5, portage SNES sans comptage de cycles — 30 décembre 2026

Le portage SNES (`--snes-port`) suit désormais le modèle NES et PCE : aucun débit ni contrôle de budget dans le C
généré. Une branche arrière dont le corps ne fait que lire et tester rend la tranche (drapeau de NMI, ports de l’APU,
`$4212`). Les autres arcs arrière décomptent des tours (65 536) : un sondage non reconnu rend la main au lieu de
bloquer. C’est un garde-fou, pas un compte de cycles ; un tel sondage tourne alors très lentement.

`test_snes_port.py` vérifie l’absence de budget, puis une cartouche dont la boucle principale attend un drapeau posé
par la NMI (40 trames, même image que l’interpréteur). `snes_random` et le bout en bout passent.

Instructions hôte par instruction d’origine du portage, banc `--n2n4n` (état invité identique sur les trois charges) :

| Charge | Fidèle | Portage avant (6502-1a) | Portage |
|---|---:|---:|---:|
| `ram_compute` | 18,95 | 21,62 | 19,71 |
| `calls_branches` | 105,00 | 65,00 | 63,91 |
| `hw_interrupts` | 268,04 | 268,40 | 168,43 |

L’objectif (diviser par deux le coût du fidèle) n’est pas atteint sur la boucle RAM : le coût restant est celui des
accès et des drapeaux, pas des cycles. Aucun jeu réel essayé : les sondages à écriture ou à index dans la boucle ne
sont pas reconnus.

## Mesures sur jeux réels et modes (30 décembre 2026)

- **Code en RAM (6502-6).** 1800 trames sans manette : aucune instruction sur deux jeux NES ; sur SNES, 0 à 7 846
  instructions interprétées en WRAM sur plus de 9 millions (trois jeux) ; sur PC Engine, moins de 1 % (182 000 sur un
  jeu, les quatre autres près de zéro). La traduction des versions gardées n'est pas entreprise. SA-1, SPC700 et
  Super FX restent interprétés : aucun des jeux mesurés n'utilise SA-1 ni Super FX.
- **HuCards américaines.** Lignes de données inversées et en-tête de 512 octets : m0boy et deepeel les chargent.
- **Deux modes.** Fidèle = cycles comptés, contrôle après chaque instruction (seul mode fidèle SNES désormais) ;
  rapide = portage. Le contrôle en tête de région coûtait 25 à 47 % d'instructions hôte de plus sur trois jeux.
- **Portage SNES, premier jeu réel.** Illusion of Time restait noir : le raccourci d'un registre à adresse connue
  n'écrivait que l'octet bas d'une écriture 16 bits. Corrigé ; l'écran titre est rendu comme en fidèle.
  Sans comptage, la marge « pire cas du bloc » avant un évènement n'a plus lieu d'être : à zéro, instructions hôte sur
  1 800 trames, portage / interpréteur : Actraiser 9,3 / 32,0 G, Illusion of Time 10,1 / 37,0 G, Terranigma
  9,9 / 36,0 G. Reste interprété (1,4 à 1,6 M pas) : surtout la fin de chaque attente avant un évènement vidéo (une
  adresse par jeu, 80 à 92 %), puis des points d'entrée absents de la couverture (4 à 11 %) ; NMI, DMA et code en WRAM
  sont négligeables.
  Essai écarté : franchir l'évènement en avançant seulement l'horloge, sans interpréteur. Les pas interprétés baissent
  de 40 à 74 %, mais Illusion of Time reste noir et Actraiser coûte 5 % de plus : le franchissement ne refait pas tout
  ce que l'interpréteur fait à un évènement. Une version générique devra partager ce traitement, pas le recopier.
  Appels directs sans condition de marge : moins de 0,5 % de gain. Profil du portage d'Illusion of Time (1 800 trames) :
  son (SPC700 et DSP, cycle par cycle) environ 55 %, boucle de trame et vidéo 14 %, interpréteur 10 % ; aucune région
  traduite au-dessus de 1,5 %. Le processeur principal n'est plus le levier : le prochain gain passe par le son et la
  vidéo du portage. Dérouler les 32 pas du DSP ne gagne rien (l'édition de liens le fait déjà).
- **Ensuite.** Un hybride fidèle (deux corps par bloc, avec et sans contrôles), sur mesures, après le portage.

## Clôture de 6502-6 — 31 décembre 2026 : une décision par processeur

| Sujet | Décision |
|---|---|
| Code en RAM (NES, SNES, PCE) | Versions gardées non entreprises : moins de 1 % des instructions sur les jeux mesurés le 30 décembre. |
| SPC700 et DSP | Traités par leur plan propre (`snes/`, son natif). |
| SA-1 | Non traduit, `snes_sa1_run` l’interprète. Travail restant et non une limite technique : raccorder le traducteur 65C816 avec le bus et l’ordonnancement du SA-1. Aucune cartouche SA-1 disponible pour l’essayer. |
| Super FX | Autre jeu d’instructions : chantier séparé, non ouvert. Ce n’est pas une limite technique. |
