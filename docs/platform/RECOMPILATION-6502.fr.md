# Recompilation 6502 et dérivés — contexte permanent

Audit du 28 décembre 2026. Sources de deepeel `514f5c3c` (travail en cours dans le noyau et les tests) et de `../m0boy` `6af54083`. Les constructions locales ont leur propre historique. Les chemins commençant par `recompiler/` et `targets/` sont relatifs à m0boy.

**Objectif final — accélérer l’exécution en réduisant fortement le nombre d’instructions hôte exécutées par instruction d’origine.** Un seul moteur de recompilation pour NES, PC Engine et SNES, spécialisé à la génération. Conserver deux sorties, machine fidèle et portage natif. La fusion est acquise quand le même moteur produit les trois cibles. Le gain de vitesse se démontre séparément sur chacune.

**Prochaine action — 6502-0 puis 6502-1** (voir « Étapes ajoutées »). Pour 6502-1, établir le coût de départ des trois émetteurs actuels avant de déplacer le code. Commencer par une boucle RAM à nombre d’itérations connu, puis la cartouche UxROM décrite ci-dessous. L’ordre général reste Saturn, puis GBA et GP32.

## Architecture et périmètre constatés

Conserver le [modèle fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) comme oracle du [portage natif](../RECOMPILATION-PORTAGE.fr.md). Comparer aussi au mode interprété pour isoler les erreurs communes aux deux générations. Les coûts et priorités de l’[audit du 26 décembre](../RECOMPILATION-AUDIT.fr.md) sont des repères historiques. En particulier, les trois émetteurs produisent déjà des indications de prochaine entrée sur certaines sorties connues. Mesurer les recherches encore effectuées avant de modifier l’aiguillage.

- **Découverte.** Suivre `src/mach/{nes,pce,snes}_machine.c`, `src/explore/core_observe.c` et `core_closure.c` dans le même répertoire d’exploration. Appliquer la [norme de couverture](../COUVERTURE.fr.md) et le [contrat v1](../m0boy-consommation.fr.md). Distinguer début d’instruction, entrée dynamique, chemin forcé et cible déduite. Dans deepeel, indexer la ROM par `dp_rom_index`. Garder à part PC invité, contexte, version des octets en RAM et provenance de copie.
- **Socle NES et PCE.** Lire `recompiler/include/m0boy/cpu/m6502/translator.h` et `recompiler/src/cpu/m6502/translator.cpp`. Le traducteur partage sélection, construction des régions, analyse des drapeaux vivants et tables d’aiguillage. Chaque `recompiler/src/system/<cible>/emitter.cpp` fournit la vue mémoire, les instructions, les coûts et les accès matériels. En portage, les appels directs connus, les accès constants et les attentes remplacent une partie du travail de la machine fidèle.
- **SNES.** Le 65C816 possède actuellement un émetteur séparé qui servira de témoin pendant la fusion. La largeur des opérandes dépend de l’état du CPU. Le SA-1 est un second cas 65C816, à suivre séparément. Le SPC700, le DSP et le Super FX interviennent dans la synchronisation, hors du traducteur 6502. Aucune cible autonome 6502 générique ou 65C02 trouvée dans les systèmes de ce dépôt.

| Cible et option m0recomp | Identité du code et chemin actuel | Point à vérifier |
|---|---|---|
| [NES](nes/RECOMPILATION.fr.md) · 2A03 · `--nes-port` | `nes/generator.cpp::read_coverage` reconstruit PC et banque depuis l’offset PRG. Le générateur accepte NROM et UxROM (0 et 2). Pour un PRG de plus de 32 Kio, la dernière banque devient fixe à $C000, contexte $FF. `targets/nes/runtime/6502.c` assure le repli. | La dernière banque également visible à $8000 peut perdre cet alias à l’import. Tester cette hypothèse. La réussite de `nes_mmc3` dans deepeel ne démontre aucun support du mapper 4 par le générateur. |
| [PC Engine](pce/RECOMPILATION.fr.md) · HuC6280 · `--pce-port` | PC et huit MPR empaquetés, MPR0 en premier. `targets/pce/runtime/huc6280.c` consulte `pce_gen_lookup(pc, mpr_key)`. Le portage traite JSR et BSR et les attentes par ligne. | Après TAM, vérifier la toute prochaine lecture de code, les autres fenêtres et le retour d’IRQ. Distinguer HuCard et code chargé en RAM depuis le CD. |
| [SNES](snes/RECOMPILATION.fr.md) · 5A22/65C816 · `--snes-port` | K:PC et `snes_ctx_pack(K, DBR, D, P, E)` pour la banque, la page directe et M/X/E. L’émetteur suit les changements prouvés et coupe les chemins incertains. `targets/snes/runtime/snes_cpu.c` vérifie la fenêtre temporelle et peut imposer l’interpréteur avec `s9x_idle_skip`. | Vérifier les changements de largeur, les appels longs et le comptage résiduel. Dans `snes_sa1.c`, `snes_sa1_run` appelle `snes_interp_run`. Une réussite du CPU principal ne valide donc aucune traduction SA-1. |

## Base de vérification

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

## Mesurer le gain à travail identique

Les [mesures du 26 décembre](../RECOMPILATION-AUDIT.fr.md) estimaient le coût CPU à **9,1** instructions x86 par instruction NES, **15** sur PCE et **environ 89** sur SNES. Elles soustrayaient une boucle d’attente et estimaient le nombre d’instructions à partir des cycles. Les révisions ont changé depuis. Refaire le point zéro avant de fixer les budgets absolus.

**Premier objectif proposé** pour le portage natif sur la boucle de calcul et de mémoire ordinaire de chaque cible, diviser au moins par deux le coût CPU du fidèle actuel reconstruit en 6502-1. Publier aussi le gain par rapport au portage déjà disponible. Sur les scénarios complets, exiger une baisse reproductible du temps par trame. Une boucle plus courte ne suffit pas à valider l’accélération d’un jeu.

1. **Fixer le travail invité.** Dans une exécution de référence instrumentée, compter les instructions d’origine effectivement exécutées entre deux repères déterministes. Vérifier ce nombre par le décompte analytique de la boucle synthétique. Garder ce même dénominateur pour tous les candidats, y compris si un appel disparaît ou si une attente est sautée. Séparer calcul actif et attente. Distinguer 5A22 et SA-1.
2. **Compter le travail hôte.** Mesurer en Release sans instrumentation de trace avec `perf stat -e instructions:u,cycles:u` sur l’intervalle correspondant, tous fils de l’hôte inclus. Pour isoler le CPU, exécuter N puis 2N tours à périphériques constants et diviser la différence d’instructions hôte par la différence d’instructions invitées. Vérifier la linéarité à 4N. Inclure appels, aiguillage, gardes, accès mémoire et replis. Si les compteurs sont indisponibles, signaler la mesure manquante.
3. **Vérifier la vitesse globale.** Rejouer les mêmes entrées pendant 600 trames après échauffement, sans limiteur ni synchronisation verticale, à rendu et son identiques. Rapporter instructions hôte totales par trame, ratio global sur le compte invité de référence et temps mural par trame. Isoler les coûts vidéo, audio et coprocesseurs par profilage. Sur GPU, attendre la fin du travail soumis. Ne pas attribuer au CPU un gain obtenu en déplaçant du travail vers le GPU.
4. **Comparer sur la même machine.** Figer compilateur, options, affinité, couverture et entrées. Alterner ancien et nouveau sur au moins cinq répétitions, publier médiane et dispersion. Comparer interpréteur, anciens fidèle et portage, puis nouveaux fidèle et portage. À résultat équivalent, refuser une régression reproductible du temps par trame. Conserver les valeurs brutes pour distinguer effet de la fusion et effet des optimisations.

| Révision, cible, mode, scénario | Instructions invitées de référence | Instructions hôte | Hôte/invitée | ms/trame | Replis et recherches par 1 000 instructions | Taille du code hôte | Fidélité |
|---|---:|---:|---:|---:|---:|---:|---|
| À remplir en 6502-1 | — | — | — | — | — | — | — |

## Architecture cible

Faire évoluer `recompiler/src/cpu/m6502/` par extractions successives. Aucun test de variante dans la boucle chaude lorsque la cible est connue à la génération.

| Couche | Responsabilité commune | Spécialisation conservée |
|---|---|---|
| Décodage et analyse | Identité PC + contexte, opérandes typés, effets sur registres, drapeaux et mémoire, successeurs | Opcodes, décimal, largeurs, adressage et règles de débordement propres au 2A03, HuC6280 et 65C816 |
| Graphe et émission | Sélection par couverture, régions, fonctions, drapeaux vivants, appels, retours, tables et gardes | Résolution des banques, modification du contexte et conditions d’entrée |
| Temps et attentes | Échéance, coût maximal par entrée et région en fidèle, attentes explicites en portage | Coûts du bus, interruptions, DMA et événements des machines |
| Exécution | Contrat de sortie, état observable, reprise et compteurs | Bus et périphériques de chaque système, ordonnancement distinct du 5A22 et du SA-1 |

## Plan de fusion et critères de sortie

### 6502-1 — figer les témoins et le banc de mesure

Reconstruire les deux projets à révisions consignées. Automatiser les mesures ci-dessus sur trois charges séparées par cible, calcul et RAM, appels et branchements, puis accès matériels et interruptions. Archiver la couverture, les compteurs, le désassemblage des boucles et les résultats de référence. Garder les anciens émetteurs disponibles pour comparaison jusqu’à 6502-6.

Pour le premier test de bout en bout, générer avec `tests/build_fixtures.py` une UxROM de quatre banques de 16 Kio. Depuis la fenêtre fixe, appeler deux routines à $8000 qui écrivent deux signatures distinctes en RAM, puis sélectionner la dernière banque aussi à $8000. Exporter la couverture v1 de deepeel et l’utiliser sans retouche dans m0recomp. Vérifier les offsets PRG, les entrées traduites et les signatures dans l’ordre de l’interpréteur. Localiser tout alias perdu entre observation, export, import et aiguillage. Un repli ne doit pas masquer une entrée absente.

### 6502-2 — généraliser les adresses et les transitions de contexte

Dans `translator.h`, traiter ensemble `Key::pc`, `Ins::addr/next/target`, les lectures, recherches, étiquettes et tables encore limitées à 16 bits. Représenter K:PC sur 24 bits utiles en conservant le bouclage propre à chaque opération. Reprendre de la SNES la distinction entre contexte d’entrée et contexte après instruction (`follow_ctx`). Une valeur inconnue impose une garde ou une sortie comptée. Conserver les index ROM compacts.

Valider sur PCE un TAM simple puis multiple, le même PC sous deux vues MPR et BSR/RTS. Sur SNES, décoder au même PC deux largeurs d’immédiat sous REP/SEP, puis tester XCE, PLB, le passage par $FFFF et JSL/RTL. Comparer longueurs, cibles, contextes et écritures. Vérifier que les boucles NES/PCE ne paient aucun traitement 24 bits inutile.

### 6502-3 — faire passer les trois cibles par le même moteur fidèle

Extraire de `snes/emitter.cpp` les règles 65C816 et raccorder successivement sélection, graphe, formation des régions, émission et aiguillage communs. Remonter `may_io`, `max_cost` et les marges par entrée et région sous forme d’interface de coût spécialisée. Appliquer à la SNES l’analyse commune des drapeaux après validation des effets par variante. Comparer à chaque bascule les entrées réellement prises, les replis et l’état aux frontières.

Décaler un événement de part et d’autre d’une frontière de région. Couvrir $2002, sprite zéro, NMI et DMA sur NES, vitesse, transfert en bloc et IRQ raster sur PCE, IRQ H/V, HDMA et échanges SPC700 sur SNES. Modifier une routine copiée en RAM et prouver l’invalidation de l’ancienne version. Sortie attendue, les trois modes fidèles passent les tests sans régression de temps reproductible.

### 6502-4 — diminuer le coût du code hôte produit

Classer les postes par instructions hôte consommées sur les profils de 6502-1. Activer et mesurer chaque transformation séparément, puis ensemble. Examiner le désassemblage pour vérifier que le compilateur hôte a effectivement éliminé le travail visé.

- Garder les registres invités en variables locales entre blocs. Propager constantes et largeurs, éliminer calculs de drapeaux et écritures mortes, matérialiser l’état aux sorties observables, IRQ et replis.
- Enchaîner les blocs prouvés et résoudre les appels directs. Pour les retours, vérifier adresse, pile et contexte avant de court-circuiter l’aiguilleur. Mesurer recherches et sauvegardes évitées.
- Mettre en ligne les accès RAM/ROM prouvés. Sortir les gardes invariantes des boucles quand le mapping reste stable. Conserver les effets de bus, les écritures de mapper et les lectures sensibles au temps.
- En fidèle, amortir les contrôles de budget jusqu’à l’échéance prouvée. Contrôler aussi la taille du code et les cycles hôte pour éviter qu’une expansion excessive ralentisse l’exécution.

### 6502-5 — unifier le portage natif

Étendre au 65C816 les fonctions et appels directs du commun. Commencer par la LoROM synthétique où le budget résiduel est observé. Remplacer les boucles d’attente prouvées par des rendez-vous à la trame, à la ligne ou à l’événement requis. Vérifier l’absence de débit de cycles sur les chemins convertis, le nombre de réveils, les écritures visibles, l’image et le son. Compter les passages restants par le fidèle ou l’interpréteur. Rejouer le banc complet et publier l’écart à l’objectif pour chaque cible.

### 6502-6 — retirer les doublons et étendre la couverture

Retirer les anciens chemins de génération après parité et mesures comparatives archivées. Garder le fidèle commun sélectionnable et l’interpréteur de référence. Réutiliser la fenêtre commune dans tous les modes. Traiter ensuite séparément le SA-1 avec la variante 65C816, les versions de code PCE CD en RAM et les fenêtres MMC3. Chaque extension doit prouver l’exécution traduite et publier son coût propre.

### À conserver à chaque reprise

- Consigner ici date, révisions, binaire effectivement utilisé, commandes, scénario, résultats et prochaine action vérifiable. Reporter les détails propres à chaque machine dans son journal. Si le noyau change, lancer aussi `ctest --test-dir build --output-on-failure`.
- Pour toute divergence d’exécution, utiliser `deepeel desync` contre une référence identifiée. Si une analyse manuelle est nécessaire, généraliser le diagnostic dans desync, le tester sur la capture et le commiter. Aucune exception par jeu.
- Garder les ROMs réelles hors dépôt. Pour un film, résoudre les métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py` et arrêter si l’API TASVideos ne le résout pas. Les observations sur une machine logicielle ne constituent pas des mesures matérielles.

## Manques relevés à la relecture (28 décembre 2026)

Relecture du code de m0boy `b54d0a91`, sans exécution nouvelle. « À vérifier » désigne une hypothèse non démontrée.

### Couverture et code traduit

| Manque | Constat dans le code | À faire |
|---|---|---|
| Alias de banque NES | `nes/generator.cpp::read_coverage` recalcule PC et banque depuis l'offset PRG et ignore les jetons `@` de la ligne. La dernière banque vue à `$8000` est donc perdue : ce n'est plus une hypothèse. | Lire les adresses `@` (et le contexte) de la couverture ; offset seulement en repli. Test : la cartouche UxROM de 6502-1. |
| Mappers NES | Seuls 0 (NROM) et 2 (UxROM) sont acceptés. Le plan ne nomme que MMC3. | MMC1, MMC3, CNROM (sans bascule PRG, donc peu coûteux), AxROM. Un mapper par commit, avec fixture synthétique. |
| Code en RAM | NES : rien sous `$8000` n'est exporté ni traduit (RAM et PRG-RAM). SNES : le générateur ne lit que des octets ROM, le code en WRAM reste interprété. PCE CD : à vérifier. | Versions de code gardées par leurs octets, comme `cpu/z80/ram_code.cpp` et `--rtcode` de la Game Boy. Compter les instructions RAM exécutées avant de prioriser. |
| Opcodes non officiels NES | L'interpréteur les exécute ; la table du traducteur ne contient que les opcodes documentés. | Compter leur part à l'exécution ; traduire les stables utilisés. |
| Autres processeurs | SPC700, SA-1, Super FX et les autres coprocesseurs SNES sont interprétés. | La convention « un traducteur par processeur » impose, pour chacun, un traducteur ou une justification écrite. Le SPC700 tourne sur toutes les cartouches : le profiler en premier. |

### Fidélité du CPU

- **Aucune référence externe dans `tests/`** (ni nestest, ni Klaus Dormann, ni SingleStepTests 65x02/65816). Ajouter un
  CTest qui prend le corpus par une variable d'environnement, hors dépôt, « skip » sans lui, en interprété, précis et
  rapide. À faire **avant** de déplacer du code entre émetteurs.
- **Différentiel aléatoire** code généré contre interpréteur, par cible : banques, appels, tables de sauts, pile
  manipulée, code modifié, interruptions à échéances aléatoires, couverture complète puis amincie.
- **À vérifier sur NES**, chacun par un test écrit d'après la documentation : prise d'IRQ retardée d'une instruction
  après `CLI`, `SEI` et `PLP` (l'interpréteur teste `I` directement) ; détournement de `BRK`/IRQ par une NMI ;
  lectures factices de l'adressage indexé (visibles sur `$2002`, `$2007`, `$4015`) ; double écriture des instructions
  lecture-modification-écriture sur un registre ou un mapper ; vol de cycles par le DMC pendant un DMA.
- **HuC6280** : drapeau `T`, mode décimal, `TAM` au milieu d'une région, transferts en bloc interrompus.
- **65C816** : mode décimal 16 bits, mode émulation (`E`), adresses qui bouclent dans la banque ou en page directe,
  `MVN`/`MVP` interrompus, `WAI`/`STP`.

### La fusion est un moyen, pas le but

`translator.h` écarte aujourd'hui le 65C816 à dessein : largeurs variables, contexte et adresses 24 bits, comptage des
cycles. Le plan ne répond pas à ces raisons. Le but annoncé est de baisser les instructions hôte ; la fusion ne le fait
pas à elle seule.

- Partager ce qui ne dépend pas du jeu d'instructions : sélection, graphe, régions, vivacité, appels et retours,
  tables d'aiguillage. Garder un décodage et une sémantique par processeur.
- Critère d'arrêt : si une extraction fait perdre du temps à la NES ou à la PCE, ou complique le commun de conditions
  propres au 65C816, la conserver séparée et l'écrire.
- Les optimisations de 6502-4 qui ne demandent pas la fusion passent avant elle. La SNES, la plus chère, d'abord.

### Point de départ et conventions

- Références actuelles de `tests/bench_reference.json` (instructions hôte par instruction invitée) : **NES 8,52,
  PCE 21,31, SNES 80,52**. Elles remplacent les 9,1 / 15 / 89 du 26 décembre ; la PCE est nettement plus chère que ne
  le dit le plan. Une branche en relecture ramène la SNES à environ 60 (appels directs entre régions) : la publier avant
  de mesurer 6502-1.
- Étendre `tests/bench_platforms.py` pour la méthode N/2N/4N plutôt qu'écrire un second banc.
- Tableau de conformité par cible, chaque case renvoyant à un test ou à une justification : lecture de la couverture v1 ;
  export v1 par le programme recompilé (présent sur les trois) ; régions à empreinte égale à l'interpréteur ;
  traducteur par processeur ; coût consigné ; aucune analyse statique dans `m0recomp` (le traducteur commun ne
  sélectionne que le profil).
- La comparaison SNES actuelle ignore le son et retire `cycles` et `run_hash` : ajouter le son, et exiger ces deux
  champs en mode précis ou justifier l'écart.
- Les commandes de vérification se lancent avec `-j1`, et non `-j4`, sur cette machine.

## Étapes ajoutées

| Étape | Travail et condition de sortie |
|---|---|
| 6502-0 — base saine | `origin/main` à jour, `m0recomp` reconstruit, relevé de vérification refait. |
| 6502-1bis — filet | Référence CPU externe et différentiel aléatoire sur les trois cibles ; chaque échec réduit à un cas. |
| 6502-2bis — couverture | Alias NES par les jetons `@`, puis mappers, un par commit. |
| 6502-3bis — code en RAM | Compter, puis traduire avec gardes d'octets (SNES WRAM d'abord si la mesure le confirme). |
| 6502-7 — autres processeurs | SPC700, puis SA-1 ; décision écrite pour le Super FX et les autres. |

Ordre conseillé : 6502-0, 1, 1bis, 4 (ce qui ne demande pas la fusion), 2bis, 2, 3, 3bis, 5, 6, 7.

## Consignes à l'exécutant

- Une étape à la fois, puis relecture. Worktree à part, sans `push` ; signer
  `Co-Authored-By: DeepSeek <noreply@deepseek.com>`.
- Aucune ROM, couverture de jeu ni corpus externe dans les dépôts. Aucun code d'un autre émulateur.
- Ne jamais mettre à jour une empreinte ou une référence de banc pour faire passer un test sans expliquer l'écart.
- Compiler avec `-j1`, sans LTO, tests avec `SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy`.
- Annoncer ce qui n'a pas été essayé.
