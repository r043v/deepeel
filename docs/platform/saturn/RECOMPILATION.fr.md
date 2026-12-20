# Saturn — plan de recompilation statique SH-2 par régions

[Guide complet du natif PC](NATIF.fr.md) — campagne, compilation, jeu,
collecte du `-found.code`, recompilation et comparaison des exécutions.

**Reprise du 20 décembre 2026 (13h40)** : l'exécution suit
[PLAN-NATIF.fr.md](PLAN-NATIF.fr.md) — contexte dédié par SH-2, régions par blocs depuis
les sites, chaîne esclave, 68000 natif, GPU, LTO et PGO. Le plan ci-dessous (lots 0 à 5)
reste la référence des critères de passage ; son prototype de 256 PC est dépassé par les
paquets P1 à P4 du nouveau plan.


**Décision proposée le 20 décembre 2026.** Générer hors ligne des régions C
à entrées multiples dès le premier prototype. Reprendre le découpage du
68000 Mega Drive et la vérification de contexte du 65C816 SNES. Garder la
spécialisation par mot en secours pour les anciens profils. Ce plan remplace
l'ordre B0–B4. Il ne demande ni génération de code à l'exécution ni cache de
blocs prédécodés à construire avant de tester l'AOT.

**Premier résultat attendu.** Une fixture générée exécute une boucle SH-2
en WRAM, revient au début par un saut C local, sort sur échéance et reprend
au milieu de la région. Une réécriture du corps de boucle déclenche un repli
exact. Les trois chemins (interpréteur, spécialisation par mot, régions)
produisent le même état après chaque pas.

## Prototype isolé du 20 décembre 2026

Le rejeu direct accepte `--sh2-sites` en complément de `--sh2-coverage`.
Sur 10 000 trames, le profil contient 81 812 lignes de sites et 10 658
mots distincts avant filtrage. Chaque ligne distingue le CPU, le PC logique,
le mot, la présence en slot et le nombre de fetchs. Ce profil ne décrit
pas l’ordre des instructions. Ne pas le fusionner comme une liste de mots.

Le générateur expérimental sélectionne au plus 256 sites du maître en
WRAM, sans slots, parmi les opérations sur registres et BT/BF sans délai.
Le C produit accepte une entrée à chaque site. Il relit le mot avant
exécution et transmet le mot déjà lu au chemin générique en cas de
réécriture. La fin de pas est commune. Les échéances, IRQ, rattrapage de
l’esclave et sorties de budget restent vérifiés. Les lectures en tête des
boucles de scrutation et l’esclave restent hors des régions.

Le patch local pour m0boy `5f17b6c` fournit `SATURN_HAS_REPLAY_BATCH`.
Sans cette interface, deepeel garde `saturn_step`. Avec elle, le rejeu
rapide attend l’entrée IP et conserve le pas simple pour les sondes PC
et les captures à une ligne précise. Voir les [fichiers du prototype](AVANCEMENT.fr.md#recompilation).

Les 1 036 cas synthétiques passent pour les budgets, échéances, reprises
internes, cache et réécritures testés. Sur les 1 500 premières trames,
`deepeel desync` confirme la parité avec la référence archivée. Le compteur
atteint 78 045 018 pas en région et zéro mot inattendu. Les PC non
sélectionnés ne sont pas inclus dans ce dernier compteur. Sur le même exécutable isolé, les captures avec et sans régions
sont identiques sur 1 500 trames. Le compteur instructions:u descend de
288 346 043 995 à 275 334 174 621 (−4,51 % sur cette paire de mesures).
La capture longue est identique octet par octet à aot10/ref.dsy sur
10 000 trames, avec 1 014 769 808 pas en région et 19 174 échecs de garde.
Voir `output/nights/aot10/batch/validation.log`. Ce résultat porte sur deepeel, pas sur un hôte PC
autonome capable de rejouer le film.

## Point de départ historique

- Dans deepeel, `src/mach/saturn_machine.c` collecte les mots distincts.
  Les 9 096 mots observés sur NiGHTS ne renseignent ni les PC ni le temps
  passé dans chaque boucle. Voir le relevé historique en fin de page.
- Dans m0boy, `recompiler/src/main.cpp` filtre SATURN_SEQ et génère
  `saturn_native_ops.inc`. Dans `targets/saturn/runtime/sh2.c`, `chain`
  enchaîne déjà les pas mais rappelle `step_body` à chaque instruction.
  Le gain recherché vient de la suppression du décodage et des recherches
  de cible répétées dans une région.
- Modèles à reprendre dans `recompiler/src/system/` :
  `megadrive/emitter.cpp` pour les entrées, labels et sorties sur budget,
  `snes/emitter.cpp` pour revérifier une cible suggérée,
  `nes/emitter.cpp` pour sélectionner les instructions sous budget de taille.
  La WRAM Saturn exige en plus de vérifier le code réellement visible.

## Lots et critères de passage

### 0 — Établir la référence et les mesures

1. Recompiler les tests concernés. Isoler les écarts de `saturn_bus`
   (lectures, écritures et remplissage après DMA) avec `saturn_cache` et
   [les références SH-2](cpu/SH2.md). Documenter le profil de timing utilisé.
   Corriger la cause prouvée avant de valider une optimisation du bus.
   Le développement du profil peut avancer en parallèle.
2. Étendre `tests/test_saturn_native.c` avec une comparaison au premier
   pas divergent. Enregistrer CPU, PC, mot, cycles, ordre des accès, IRQ,
   échéance et état des deux cœurs. Comparer aussi les sorties de lot après
   synchronisation, sans imposer un vidage supplémentaire au chemin mesuré.
3. Distinguer les entrées de région, instructions exécutées en région,
   spécialisations isolées, pas interprétés et motifs de sortie. Compter
   séparément les slots et les tours d'attente élidés. Vérifier que
   `--interp` neutralise les deux niveaux compilés.

**Passage.** Un même programme synthétique produit deux traces identiques
avec et sans spécialisation par mot. Une divergence injectée est localisée.

### 1 — Conserver le code observé et ses variantes

- Ajouter un profil de régions distinct, extension proposée `.sh2r`.
  Conserver `--sh2-coverage` et `deepeel-saturn-sh2-v1` tels quels.
  `src/explore/auto.c:prof_merge` interprète les quatre premiers chiffres
  des lignes comme un opcode. Fournir un lecteur et une fusion dédiés,
  y compris reprise, processus enfants, sessions jouées et répertoire `found/`.
- Observer le mot issu de `fetch` sans relire le bus. Couvrir les chemins
  rapides, les deux CPU et le slot. Enregistrer identité du jeu et du BIOS,
  CPU, PC logique complet, suite exacte des mots, rôle du slot et nombre
  de passages. Conserver les variantes d'un même PC. Une adresse physique
  seule perd les alias et les différences de visibilité du cache.
- Former les séquences par CPU. Couper sur discontinuité, transfert avec son
  slot, exception, restauration ou changement de chemin. Ne jamais joindre
  deux fragments issus de fourches différentes. Distinguer exécution
  naturelle, forcée et provenance inconnue. Les parcours forcés enrichissent
  les candidats sans gonfler les fréquences du jeu naturel.
- Dédupliquer les suites, trier de façon déterministe et ne compter chaque
  capture qu'une fois à la reprise. Refuser les profils incompatibles ou
  tronqués avec un diagnostic. Garder les captures réelles hors dépôt.

**Passage.** Deux chargements différents au même PC survivent à la fusion.
Réimporter une capture ne change aucun compteur. Le profil v1 reste lisible.

### 2 — Générer et exécuter la première région

- Ajouter dans m0boy `recompiler/src/system/saturn/emitter.cpp` et son
  interface. Brancher le lecteur sur `--coverage` et inclure les sources
  générées dans les projets `desktop` et `pc`, y compris les cibles embarquées
  dans m0recomp. Tester la construction hors des deux arbres sources.
- Commencer par le maître en WRAM, ALU sur registres, comparaisons et
  BT/BF sans slot. Utiliser `saturn_decode` hors ligne pour relier les
  successeurs directs connus. Une fonction C par région, un switch
  d'entrée, des labels locaux et un retour au répartiteur pour toute
  sortie inconnue. Éviter la récursion entre régions.
- Partager les primitives de `sh2.c` pour le début et la fin du pas.
  Conserver les contrôles d'IRQ, erreurs, HLE, attente de fetch, interlocks,
  pipeline du multiplieur, cycles dus et échéances. Exécuter le fetch une
  seule fois. Si le mot diffère, poursuivre le chemin générique avec ce mot
  au même stade du pas. Un nouvel appel à `step_body` depuis son début
  doublerait potentiellement les effets du bus.
- Après chaque pas maître, conserver `slave_catch_up` et les conditions
  d'arrêt de `chain`, y compris le budget de pas et les boucles d'attente.
  Sortir avant le pas pour une fourche forcée ou une observation encore
  non prise en charge. Conserver le chemin de référence pour l'exploration.

**Passage.** Générer la fixture annoncée en tête de page via
`tests/build_fixtures.py`. Vérifier le retour local effectivement exécuté,
la reprise à chaque entrée et la consommation unique du fetch divergent.
Mesurer le coût par tour avant d'élargir le jeu d'instructions.

### 3 — Étendre la couverture sans modifier l'ordre du bus

| Extension | Essai discriminant |
|---|---|
| Branches retardées, appels et retours | Branche prise puis non prise, slot relatif au PC, slot modifié, exception illégale. Garder le couple dans un seul pas et le PC opérande du slot calculé depuis la destination. |
| Accès WRAM et transferts | Charger puis consommer immédiatement, réécrire le mot suivant par CPU, DMA SH-2 puis SCU, traverser une ligne de cache, purger CCR et comparer les alias. |
| Plusieurs versions au même PC | Charger A, B puis A depuis le CD synthétique. Vérifier chaque mot vu par le CPU, y compris si le cache conserve une ancienne version. |
| Esclave compilé | Deux CPU sur un verrou partagé, écriture de code par l'autre CPU et réveil par IRQ. Vérifier l'ordre des transactions et des interruptions. |
| Périphériques et attentes | Comparer les lectures TVSTAT, fins de dessin, DMA et IRQ aux bornes de lot. Conserver les optimisations de boucle existantes quand leurs préconditions tiennent. |

**Passage.** Pour chaque ligne, état et transactions identiques au chemin
de référence. Tester aussi le repli en plein parcours. Un slot divergent
reprend dans le traitement du slot sans réexécuter la branche.

### 4 — Fermer la boucle de couverture et de validation

- Relier le code généré au banc de rejeu de deepeel pour bénéficier des
  entrées et captures DSY4 existantes. Prévoir une cible de test liant le
  runtime généré à la place du runtime habituel, sans seconde machine.
  Résoudre les films via TASVideos avec `tools/tasmeta.py` et arrêter le
  rejeu si les métadonnées manquent. Garder le lecteur livré autonome.
- Rendre les observations DSY compatibles avec les régions. Exiger un
  compteur de pas en région strictement positif sur chaque essai AOT.
  Sinon, une capture identique pourrait seulement tester l'interpréteur.
- Collecter les entrées manquées et les variantes nouvelles pendant le jeu.
  Fusionner, régénérer et vérifier que le second build couvre la variante
  absente du premier. Conserver toutes les observations même si le budget
  de code généré privilégie les régions fréquentes.

**Passage.** Sur NiGHTS, comparer les 1 500 premières trames DSY4 octet par
octet entre interpréteur et régions, puis reprendre le contrôle de synchronisme
sur 8 700 trames contre Saturnus. Séparer tout écart déjà présent dans
l'interpréteur d'une régression AOT. Ajouter un second jeu sollicitant les
deux SH-2 et un parcours distinct de celui qui a servi au profil.

### 5 — Optimiser sur mesures

Comparer les trois modes dans le même binaire avec les mêmes entrées,
BIOS, NVRAM initiale, options vidéo et audio, compilateur et profil de
timing. Désactiver les traces pour chronométrer. Publier la médiane de
cinq exécutions, la dispersion, les instructions hôte par trame, la taille
du code, le temps de compilation et les taux de repli par CPU. Compter
les pas réels en région plutôt que les seuls mots distincts.

Tester séparément les cibles suggérées, la conservation de registres en
variables locales et la spécialisation des variantes fréquentes. Envisager
la fusion ALU ou l'allègement des gardes seulement si les mesures les
justifient et si les événements intermédiaires restent observables.
Rejouer les tests des lots 2 à 4 après chaque changement. L'objectif
historique de dépasser 0,6× le temps réel sur NiGHTS reste à réétalonner
sur la machine de mesure. Aucun gain n'est acquis à ce stade.

## Projet NiGHTS recompilé depuis la couverture de 10 050 trames (2026-12-19)

Observations de l'outil :
- couverture : `deepeel saturn explore CUE --bios B --tas film.bk2 --replay-only --dsy cap.dsy --dsy-no-image --dsy-window
  --dsy-frames 10050 --sh2-coverage nights10k.sh2` (10 050 trames capturées, environ 4,5 min, fichier de 53 Ko) ;
- `m0recomp --system saturn --target desktop --coverage nights10k.sh2 -o gen10k n.cue` : 9 096 mots SH-2 natifs ;
- le projet généré ne configurait pas : le générateur ne copiait ni `saturn_chd.{h,c}` ni `libchdr` (correctif m0boy
  `305fe3d`) ; il compile maintenant sans erreur (`saturn_host`) ;
- validation : `saturn_host n.cue --bios B --mute --steps 600000000` en natif et en `--interp` donne un état machine
  (`SATURN_STATE_DUMP`) **identique octet pour octet** ; durées 36 s contre 38 s (gain nul : la recompilation actuelle ne
  couvre que des mots isolés, pas des blocs, voir le plan ci-dessus).
- limites : l'hôte n'a pas de rejeu de film, donc la validation porte sur le démarrage (60 M et 600 M pas), pas sur les
  10 000 trames du TAS ; il reste à brancher le rejeu `.bk2` dans l'hôte pour comparer les DSY4 trame par trame.
