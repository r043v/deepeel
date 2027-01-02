# PICO-8 — Plan permanent du portage natif

## Reprise immédiate

- **2 janvier 2027 — femto8 est retiré** ([F8](JOURNAL.fr.md#f8), [F9b](JOURNAL.fr.md#f9b), [F10](JOURNAL.fr.md#f10)). Dessin, bibliothèque et audio réécrits en salle blanche ; essais sur empreintes figées (`python3 -B tests/pico8_all.py`). META : Celeste à 30 images par seconde, 45,7 sans plafond en jeu contre 43,4 avant la réécriture. [F6b à F6d](JOURNAL.fr.md#f6bcd) faites dans leur partie rentable (nombres prouvés, locales `fix32_t`, appel direct des primitives ; flash -2 192 o, banc 31,42 -> 18,21). Prochaine action vérifiable : aucune imposée ; le reste de F6 est listé avec ses plafonds dans le [plan de remplacement](PLAN-REMPLACEMENT-FEMTO8.fr.md). La suite de ce paragraphe est l'historique jusqu'à F9a.
- **1er janvier 2027 — [F0a](JOURNAL.fr.md#f0a), [F0b.1](JOURNAL.fr.md#f0b1) et [F0b.2](JOURNAL.fr.md#f0b2) validées sur hôte. [F0c.1 validée sur hôte](JOURNAL.fr.md#f0c1).** Deux cartouches réelles, trois scénarios, dix-huit captures reproductibles. [F0c.2 validée sur hôte](JOURNAL.fr.md#f0c2), 165 empreintes reproduites. [F0c.3 validée sur hôte](JOURNAL.fr.md#f0c3), 48 cas synthétiques et deux PNG. [F0c.4a validée sur hôte](JOURNAL.fr.md#f0c4a), [instructions des 45 scénarios](F0-instructions.csv) dans les deux modes. [F0c.4b mesurée sur META à la liaison](JOURNAL.fr.md#f0c4b), [74 firmwares liés et huit dépassements RAM](F0-meta.csv). [F0c.4c validée sur hôte](JOURNAL.fr.md#f0c4c), [coûts des rappels de mise à jour et de dessin](F0-phases.csv). [F0c.4d mesurée sous gm0](JOURNAL.fr.md#f0c4d), [transfert DMA à palette standard](F0-lcd.csv). [Chronométrage physique de Celeste fast](F0-lcd-meta.csv) sur 360 images, fidélité des pixels contrôlée sous gm0 seulement. [F0c.4e mesurée sous gm0](JOURNAL.fr.md#f0c4e), [piles, tas et allocations](F0-memory.csv). Budgets de comparaison à jeu et mode constants, préserver au minimum la marge de pile mesurée et ne pas augmenter flash, RAM statique, pic Val, pic après collecte ni nombre de collectes sans gain justifié. Conserver les capacités actuelles. [F1a validée sur le corpus texte](JOURNAL.fr.md#f1a), lecteur autonome par défaut dans m0boy 1ee2b529, 246 fichiers générés identiques. [F1b validée sur hôte](JOURNAL.fr.md#f1b), extraction autonome dans m0boy 69a573dc, huit PNG vérifiés et 28 refus. [F1c validée sur le corpus disponible](JOURNAL.fr.md#f1c), m0boy 1a5725b2 lit les PNG par défaut, 30 fichiers identiques et 14 flux invalides refusés. [F2 validée sur hôte](JOURNAL.fr.md#f2), lexer autonome `p8_lex.c`. [F3 validée sur hôte](JOURNAL.fr.md#f3), analyseur `p8_parse.c`. [F4a validée sur hôte](JOURNAL.fr.md#f4a), portées `p8_scope.c`. [F4b validée sur hôte](JOURNAL.fr.md#f4b), représentation intermédiaire `p8_ir.c`, traces identiques au témoin. [F5 validée sur hôte](JOURNAL.fr.md#f5), émission `p8_emit.c` et programme `p8n`, mêmes traces que le C précis de `p8c`. Suite F6, spécialisations sur la nouvelle représentation, en commençant par F6a (parité). [F6a, champs à emplacement](JOURNAL.fr.md#f6a1) : 1,044 fois les instructions de `p8c` sur Celeste. [F6a, branches et fonctions en ligne](JOURNAL.fr.md#f6a2) : 1,018 fois. [F6a, arguments et constantes](JOURNAL.fr.md#f6a3) : 1,004 fois sur `celeste`, 1,011 sur `celeste_practice_mod` ; [F6a, trames et enchaînements](JOURNAL.fr.md#f6a4) : 0,995 et 1,002 fois, fusion des lectures retirée faute de gain mesuré. [F7, `all()` et `foreach()` à nous](JOURNAL.fr.md#f7) : 0,992 et 0,999 fois, préambule de `p8c` abandonné. [F8a, `fix32.h` réécrit](JOURNAL.fr.md#f8a), ancien et nouveau identiques. [F8b, police reprise de la planche officielle CC-0](JOURNAL.fr.md#f8b). [Mesure META de `p8n`](JOURNAL.fr.md#f6-meta) : Celeste à 30 images par seconde, flash au-dessus de `p8c` rapide ; [F6e, lectures hors ligne](JOURNAL.fr.md#f6e) : flash repassée sous `p8c` rapide, 3,5 % d'images par seconde en moins. [F9a](JOURNAL.fr.md#f9a) : `m0recomp` écrit les projets avec `p8n`, femto8 n'est plus requis pour construire ; restent les références des tests. Suite F8 (dessin, bibliothèque, audio), F6b et F6c (types en virgule fixe, C scalaire), budgets META de F6. Garder les quatre cartouches refusées comme tests de la spécialisation des écritures. Examiner systématiquement les optimisations du code livré et mesurer chaque variante contre la référence conservée. Les décisions P01–P15 sont historiques et remplacées par F0–F10.

### Clôture historique du plan P01–P15

- **État au 31 décembre 2026** — plan terminé. Le film entier de Celeste se rejoue sur la META à 30 images par seconde dans toutes les salles ; les modes précis (`--meta-precise`) et spécialisé passent les mêmes contrôles ([clôture](JOURNAL.fr.md#2026-12-31--pico-8--clôture-du-plan)).
- **Prochaine action** — aucune dans ce plan. Limites connues, à reprendre sur demande : `load` et `cstore` non écrits ; `cartdata` non persisté sur les consoles ; `all` et `foreach` restent en Lua ; pas de représentation intermédiaire séparée ni d'analyse d'échappement ; options de compilation mesurées sur META seulement (ESPboy, Pokitto, AKA non vérifiées).
- **Ordre révisé** — traiter les suspensions, métatables et données persistantes avant de figer P05. Reprendre ensuite le budget ARM de P03 sur META et Pokitto.
- **Décision actuelle** — conserver le lecteur et le compilateur Lua de femto8. Garder la traduction directe en C comme oracle sélectionnable. Spécialiser progressivement le programme cartouche par cartouche. Aucune hypothèse de type, d’immuabilité ou de disposition fondée sur le seul profil.
- **Critère de passage** — une étape est validée quand ses contrôles spécifiques et les contrôles communs applicables sont documentés. Indiquer séparément la portée hôte, émulateur et console.

### Entretien obligatoire à chaque étape

1. Lire ce plan et la dernière entrée du journal. Vérifier les révisions et les changements locaux des dépôts concernés. Reprendre au dernier résultat reproductible.
2. Ajouter au journal une entrée datée avec l’identifiant Pxx, les commandes depuis un répertoire indiqué, les résultats bruts utiles, les échecs et les limites. Conserver les essais négatifs.
3. Mettre à jour ici la reprise immédiate, le statut de l’étape, les décisions et les dépendances modifiées. Utiliser « à faire », « en cours », « bloqué », « validé » ou « écarté » avec un lien vers la preuve. Préciser le test suivant et son résultat attendu.
4. Si le travail touche m0boy, reporter la révision ou décrire le diff encore local. Actualiser sa documentation utilisateur si le comportement change. Ne jamais dépendre d’un fichier temporaire pour reprendre.

## Périmètre et invariants

Suivre les modèles [machine fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) et [portage natif](../../RECOMPILATION-PORTAGE.fr.md), les [conventions](../../CONVENTIONS-PLATEFORMES.fr.md) et la [norme de couverture](../../COUVERTURE.fr.md). PICO-8 fournit le programme Lua entier. Distinguer les fonctions émises, celles réellement exécutées et les sites spécialisés. Une cartouche entièrement compilée peut encore échouer sur une API absente.

| Dépôt et chemin | Responsabilité |
|---|---|
| `../femto8/src/p8_parser.c`, `src/lua/` | Extraction .p8 et .p8.png, dialecte Lua, prototypes et nombres fixes |
| `../m0boy/recompiler/src/system/pico8/` | Identification dans cartridge.cpp, projet dans generator.cpp, collecte des Proto et émission C dans p8c.c |
| Projet généré, `src/p8_gen.c`, `src/p8_cart.c` | Fonctions, globales, constantes et ressources. Modifier les générateurs à la source |
| `../m0boy/targets/pico8/runtime/` | p8rt pour Val, tables, pile et GC, fix32.h pour le calcul, p8lib pour l’API, p8main pour les trames et états, p8gfx et p8_audio pour les sorties |
| `../m0boy/targets/pico8/host/p8_host.c` | Harnais desktop sans fenêtre, captures, scénarios, statistiques |
| `../m0boy/targets/pico8/platform/p8_main.cpp` | Intégration de la cible PC avec fenêtre commune et des consoles |
| `../m0boy/tests/test_pico8_e2e.py`, `../m0boy/docs/PICO8.fr.md` | Cartouche synthétique, tests de référence, limites et mesures antérieures |
| deepeel | Plan, journal, comparaison générique des divergences avec `deepeel desync` |

Préserver le fixe 16.16, les conversions, l’ordre des effets, les captures de variables, les retours multiples et la visibilité des mutations. Actuellement, la trame appelle update ou update60, puis draw, puis prend en compte les boutons et incrémente le compteur. Toute évolution de cet ordre exige une référence explicite.

Garder les objets vivants accessibles au GC à chaque allocation. Un tampon compactable peut changer d’adresse. Les états actuels contiennent des pointeurs absolus. Tester chaque sauvegarde dans son propre binaire et comparer des données logiques entre binaires. Maintenir une seule fenêtre PC et les services communs. Ne versionner aucune cartouche réelle ni ses sources extraites.

## Contrôles communs

- **Fidélité** — mêmes entrées, graine, fréquence et durée. Comparer les deux modes à chaque trame sur les scénarios courts, puis sur les séquences longues. Distinguer le rendu femto8 du comportement propre au runtime, notamment pour le son. Une empreinte finale seule ne valide pas les trames intermédiaires.
- **Divergences** — utiliser `deepeel desync` contre une référence. Si un diagnostic manuel devient nécessaire, ajouter au comparateur une détection générique, la tester sur la capture et la commiter. Aucune règle propre à un jeu.
- **Mémoire** — exécution normale et `P8_GC_STRESS`, sauvegarde et reprise, profondeur de pile Val et pile C séparées. Contrôler les erreurs de capacité. Mesurer le tas vivant et les allocations par catégorie. Séparer hôte 64 bits et cibles 32 bits.
- **Performance** — générer témoin et candidat avec le même compilateur et les mêmes options, alterner les essais et publier médiane, dispersion et nombre de répétitions. Séparer profil instrumenté, chronométrage, audio, rendu et transfert. Le harnais force normalement une collecte toutes les dix trames. Identifier les collectes provoquées par la pression mémoire.
- **Binaire** — relever text, data, bss, carte de liaison, taille livrée et marge de pile. Examiner les appels restants dans le désassemblage. Sur console vérifier les limites du linker, du chargeur et de la RAM. Identifier toute mesure gm0 comme émulée.
- **Banc commun** — ajouter PICO-8 à `tests/bench_platforms.py` (instructions hôte par image sur une cartouche synthétique) avant P05, puis le relever à chaque étape.
- **Repli** — aucune exécution de repli par femto8 : femto8 reste le lecteur, le compilateur et l’oracle. La conversion doit annoncer, par cartouche, ce qui manque (P14). Une construction non traduite arrête la conversion, une API absente arrête le jeu avec son nom.
- **Son** — l’audio n’est comparé qu’entre natifs (le runtime mixe à 22 050 Hz, femto8 à 44 100 Hz). Les échantillons ne sont pas comparables : les deux synthétiseurs sont indépendants. La [progression du son](JOURNAL.fr.md#p14e) (sfx et motif par canal) est comparée à femto8.
- **Licence** — femto8 est sous MIT (Copyright 2023 Ben Baker). Son lecteur et son compilateur sont utilisés à la conversion, et les fonctions Lua de son API sont compilées dans le projet généré : le générateur écrit cet avis dans `LICENSE-femto8.txt` de chaque projet. Ne copier aucun code de femto8 dans m0boy.
- **Décision** — garder une optimisation si le gain est reproductible sur sa cible et si son coût en taille, mémoire et fidélité est acceptable. Sinon la laisser désactivée ou l’écarter avec justification. Les objectifs chiffrés de l’audit restent exploratoires.

## Étapes d’implémentation

L’ordre ci-dessous sert de file de travail. P01 à P03 établissent le socle. P04 est indépendant de la nouvelle représentation du programme. P05 à P11 concernent le compilateur. P12 à P15 peuvent avancer séparément une fois les contrôles correspondants disponibles.

### P01 — Référence reproductible (validée)

Depuis deepeel, utiliser un répertoire de construction dédié. Adapter les chemins si les dépôts sont ailleurs.

```bash
git rev-parse HEAD
git -C ../m0boy rev-parse HEAD
git -C ../femto8 rev-parse HEAD
work="$PWD/output/pico8"
mkdir -p "$work"
cmake -S ../m0boy -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DFEMTO8_DIR="$(realpath ../femto8)"
cmake --build "$work/build" --target m0recomp p8c
ctest --test-dir "$work/build" -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure -V
```

Vérifier la configuration effective, les chemins de sortie et les outils ARM. Un test absent ou sauté reste à traiter. Le test existant attend `fd15b7d6` à 600 trames, y compris après reprise à 300 et sous GC forcé. Relever séparément le résultat des firmwares Pokitto. Ajouter au corpus des sources synthétiques pour types mixtes, fermetures, appels variables, modifications de tables et dessin. Garder les cartouches réelles hors dépôt.

Pour reproduire le scénario hôte si la cartouche est disponible, vérifier d’abord le nom du binaire produit. Utiliser une sortie neuve à chaque génération.

```bash
run=$(mktemp -d "$work/run.XXXXXX")
"$work/build/bin/m0recomp" ../m0boy/roms/pico8/Celeste/celeste.p8.png --target desktop -o "$run/game"
cmake -S "$run/game/host" -B "$run/host" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-DP8_STACK_STATS
cmake --build "$run/host" --verbose
P8_STATS=1 "$run/host/celeste_host" --frames 30000 --buttons 18
size "$run/host/celeste_host"
```

Pour rejouer tout le corpus après construction, lancer `python3 tools/pico8_baseline.py` depuis deepeel avec les deux cartouches locales dans `../m0boy/roms/pico8/Celeste/`. Chaque lancement crée un répertoire `output/pico8/p01.*` et vérifie deux exécutions par scénario. Comparer les fichiers `results.txt` de deux générations avec `diff -u`. Les colonnes donnent le jeu, le scénario, le hash final, le SHA-256 des écrans concaténés toutes les 30 trames et celui du WAV éventuel.

Archiver sous output les options réelles, empreintes des entrées, sorties et versions. Ajouter un scénario à entrées variées, Celeste Practice Mod et une séquence à 60 Hz. Sortie attendue de P01 — une référence relançable dont les répétitions donnent les mêmes empreintes.

### P02 — Comparaison automatisée

Inventorier les interfaces de capture et les domaines de desync avant toute extension. Brancher le harnais témoin puis le candidat sur le format commun. Commencer par les 8 192 octets écran, index de trame et entrées. Ajouter palette, RNG, état logique et audio à fréquence identique. Pour les graphes de tables, préserver les alias et cycles avec des identifiants déterministes. Exclure les adresses hôtes.

Valider sur deux exécutions identiques puis une fixture perturbée à un instant connu. Exiger la première trame, le domaine et la position de la différence. Vérifier les numéros après restauration et documenter la commande réelle. Préparer une référence femto8 indépendante pour les opérations partagées.

**Validée sur hôte Linux** — [résultats et limites](JOURNAL.fr.md#p02). Lancer depuis deepeel avec les outils P01, une construction de deepeel et libdsy4, cc, libzstd, pkg-config et SDL2. Le test autonome crée sa cartouche dans un répertoire temporaire.

```bash
python3 -B tests/pico8_desync.py
```

Pour une comparaison manuelle des deux producteurs, définir `run` comme le répertoire imprimé par `python3 tools/pico8_baseline.py`. Le premier argument est un projet desktop généré. L’oracle utilise son utilitaire de lecture du script de boutons et exécute la cartouche originale avec femto8. Chaque commande compile un pilote temporaire. Employer deux projets générés différents pour comparer témoin et candidat natifs.

```bash
python3 tools/pico8_capture.py "$run/mixed" "$run/native.dsy" --input 30:16:10
python3 tools/pico8_capture.py "$run/mixed" "$run/ref.dsy" --input 30:16:10 --femto ../femto8 --cart "$run/mixed.p8"
build/deepeel desync "$run/ref.dsy" "$run/native.dsy" --domain screen
python3 tools/pico8_capture.py "$run/mixed" "$run/resume.dsy" --input 30:16:10 --restore-at 301
build/deepeel desync "$run/native.dsy" "$run/resume.dsy"
```

Par défaut, 600 trames. `--frames N` règle la durée. Pour chaque triplet `début:masque:durée`, le début part de zéro. DSY4 numérote les trames terminées à partir de 1. Les blocs communs sont `input` (masque fourni en fin de trame), `screen` (8 192 octets), `palette` (dessin puis affichage), `rng` (deux mots 32 bits petit-boutistes) et `fps`. Entre deux natifs, comparer aussi `audio` (PCM 8 bits à 22 050 Hz) et `logic` (globales modifiables et graphe accessible). Une mention « only in » indique un domaine sans témoin. Une égalité sur les blocs communs ne le valide pas.

### P03 — Profil et attribution des coûts (en cours)

[Première avancée](JOURNAL.fr.md#p03a) — table et passages validés sur mixed avec `python3 -B tests/pico8_sites.py`. Conserver les identifiants locaux à chaque génération.

[Recherches et collisions](JOURNAL.fr.md#p03b) validées sur mixed sous Linux. Conserver la séparation entre sites Lua et travail du pilote.
[Appels directs et indirects](JOURNAL.fr.md#p03c) validés sur mixed sous Linux au niveau du C émis.
[Allocations](JOURNAL.fr.md#p03d) validées sur mixed et sa variante _init sous Linux. [Omission de racine GC localisée](JOURNAL.fr.md#p03e) sur la variante _update60. [Correction validée sur hôte Linux](JOURNAL.fr.md#p03f).
[Collectes par cause et par site](JOURNAL.fr.md#p03g) validées sur quatre scénarios synthétiques sous Linux.
[Chemins génériques du C émis](JOURNAL.fr.md#p03h) vérifiés sur mixed et ses variantes. Utiliser `python3 -B tools/pico8_capture.py PROJET SORTIE --profile` sur un projet natif régénéré. Sur stderr, `PATH index famille passages` renvoie à la ligne SITE de même indice à partir de zéro.
[Bilan du corpus P01 sur hôte Linux](JOURNAL.fr.md#p03i) validé. f4 est local à la génération. Sur les deux Celeste, il correspond à l’itérateur de tables de all. Aucune spécialisation décidée.

Émettre une table reliant fonction C, Proto, instruction Lua et ligne source disponible. Compter séparément sites statiques, passages, recherches, collisions, appels directs et indirects, allocations réussies, octets, GC et chemins génériques. Instrumenter derrière une option sans coût dans le binaire normal. Produire un bilan par cible et scénario. Vérifier qu’activer les compteurs conserve les sorties et que les totaux se réconcilient. Identifier la fonction f4 par ses métadonnées avant de la spécialiser.

#### Compatibilité à traiter avant P05

- P03j, [capture des flip explicites](JOURNAL.fr.md#p03j) validée sous Linux avec `python3 -B tests/pico8_desync.py`.
- P03k, [flip natif validé sur hôte Linux](JOURNAL.fr.md#p03k). Rejouer `python3 -B tests/pico8_desync.py`. Mesurer le coût ARM des points de reprise lors du bilan P03.
- P03l, coroutines validées sur hôte Linux dans les scénarios consignés. [Référence femto8 validée sur hôte Linux](JOURNAL.fr.md#p03l1) avec `python3 -B tests/pico8_desync.py`. [Cycle natif validé](JOURNAL.fr.md#p03l2) en normal et sous P8_GC_STRESS avec restauration en suspension. Référence femto8 [après terminaison](JOURNAL.fr.md#p03l3) validée et [reprise native après terminaison](JOURNAL.fr.md#p03l4) validée sur hôte Linux dans les deux modes de GC. Reprises imbriquées validées pour deux fils sur [femto8](JOURNAL.fr.md#p03l5) et [hôte natif](JOURNAL.fr.md#p03l6), y compris la restauration en double suspension. Reprises refusées validées sur [femto8](JOURNAL.fr.md#p03l7) et [hôte natif](JOURNAL.fr.md#p03l8), avec restauration entre les deux refus. Référence femto8 de [error après yield](JOURNAL.fr.md#p03l9) validée au niveau zéro, [portage natif validé sur hôte](JOURNAL.fr.md#p03l10) avec restauration avant erreur dans les deux modes de GC. [Flip dans une coroutine](JOURNAL.fr.md#p03l11) validé sur femto8. [Portage natif validé sur hôte](JOURNAL.fr.md#p03l12) avec restauration au flip interne. [Capture ouverte pendant yield](JOURNAL.fr.md#p03l13) validée dans femto8 et [en natif](JOURNAL.fr.md#p03l14) avec restauration pendant la suspension. Les erreurs explicites sont couvertes au niveau zéro uniquement.
- P03m, métatables en cours. [Référence femto8 de getmetatable et setmetatable](JOURNAL.fr.md#p03m1) validée sur hôte Linux, [cycle natif validé](JOURNAL.fr.md#p03m2) avec GC forcé et restauration. [Référence femto8 de __index à valeur table](JOURNAL.fr.md#p03m3) validée sous Linux. [Repli simple natif validé](JOURNAL.fr.md#p03m4) avec GC forcé et restauration. [Référence femto8 des chaînes et cycles](JOURNAL.fr.md#p03m5) validée sous Linux. [Chaînes et cycles validés en natif](JOURNAL.fr.md#p03m6) avec GC forcé et restauration. [Référence femto8 de __index à valeur fonction](JOURNAL.fr.md#p03m7) validée sous Linux. [Portage natif validé](JOURNAL.fr.md#p03m8). [Référence femto8](JOURNAL.fr.md#p03m9) puis [portage natif](JOURNAL.fr.md#p03m10) de `__newindex` validés. [Référence femto8 des suspensions et erreurs dans les métaméthodes](JOURNAL.fr.md#p03m11) validée, natif à faire. Tester les appels indirects avant de spécialiser les accès et opérateurs. Vérifier mutations et cycles.
- P03n, cartdata [validé sur hôte](JOURNAL.fr.md#p03n), stockage console à faire. Vérifier dget et dset en fixe, limites, partage avec la mémoire de P14, isolation par identifiant et relecture après redémarrage dans un répertoire de test. Distinguer persistance et restauration d’état.
- P03o, langage recensé sur le corpus [couvert](JOURNAL.fr.md#p03w) sur hôte. `load` et `cstore` non écrits (P14).

### P04 — Allocateur (fait sur hôte Linux)

[Trous rangés par taille et recherche des tampons dans les listes](JOURNAL.fr.md#p04d), après les [listes par taille](JOURNAL.fr.md#p04c). La comparaison sur ARM (temps, taille, pile) reste à faire.

Dans `p8rt.c`, vérifier les invariants de la liste imm_free après GC, découpe, réutilisation et chargement. Refaire le prototype qui cherche le plus petit bloc suffisant dans cette liste en préférant l’adresse la plus basse à taille égale. Tester liste vide, égalités, bloc exact, reste minimal, fragmentation et manque de mémoire. Comparer choix des blocs, collectes, temps, taille et pile sur hôte et ARM. Garder le parcours initial si le coût des accès chaînés annule le bénéfice.

### P05 — Représentation intermédiaire et double émission

Isoler la lecture des Proto et le choix d’émetteur dans p8c et generator.cpp. Avant toute spécialisation, ajouter un générateur de programmes Lua PICO-8 à graine enregistrée, comparé natif contre femto8. Prévoir une option de projet pour le mode fidèle et le mode spécialisé, visible dans le manifeste. Décoder les opérandes, constantes, sauts, instructions couplées à EXTRAARG et plages de registres. Construire les blocs, successeurs, usages, définitions et effets de bord. Modéliser top variable, appels, fermetures et points de collecte. Commencer par une émission sans optimisation. Vérifier tous les opcodes pris en charge et comparer les sorties des deux modes. Rendre explicite chaque retour au mode générique.

### P06 — Appels directs et pile

Reporté : [mesure du 30 décembre 2026](JOURNAL.fr.md#p06m), appels sous 2 % sur Celeste.

Calculer les écritures de globales et les cibles possibles des appels. Résoudre les primitives et fonctions stables en conservant l’environnement de fermeture. Si la destination varie, garder p8_call ou vérifier la cible au point d’appel. Traiter d’abord les arités fixes et résultats ignorés, puis les retours uniques. Vérifier remplacement de fonction, nil, arguments manquants ou excédentaires, retours multiples et erreurs. Pour les appels terminaux compatibles, fermer les captures puis réutiliser le cadre. Mesurer les deux piles et les appels restants sur une récursion profonde.

### P07 — Itérateurs et fonctions de bibliothèque

Identifier les implémentations fournies par femto8 et prouver qu’elles sont encore utilisées au site concerné. Spécialiser all et foreach puis add, del et deli. Éliminer les fermetures temporaires uniquement si leur identité reste inobservable. Comparer ordre des visites et résultats sur liste vide, trous, doublons, suppression de l’élément courant, insertion pendant le parcours et boucles imbriquées. Publier les allocations et appels supprimés par trame.

### P08 — Types, constantes et registres natifs

Propager les types à travers les blocs jusqu’à stabilisation, avec fusion prudente aux branches et invalidation après mutation ou appel inconnu. Commencer par les constantes et les temporaires numériques locaux. Réutiliser fix32.h et conserver les conversions dynamiques si le type est incertain. Rematérialiser les Val visibles par les fermetures et le GC. Tester valeurs limites, fractions négatives, débordements, divisions par zéro, chaînes numériques, changement de type dans une boucle et registres partagés. Examiner le code machine et les débordements de registres sur ARM.

### P09 — Champs à emplacement fixe

Recenser les clés constantes et les sites de création de tables. Déduire les groupes de tables ayant les mêmes champs. Garder initialement des Val dans les emplacements. Tester un accès direct prouvé, puis un accès avec contrôle de disposition et repli générique. Conserver l’égalité avec les chaînes calculées dynamiquement. Invalider les indices après changement de forme et au chargement. Vérifier alias, réallocation, collisions, suppression par nil, itération et compactage. Budgéter les caches par cible. Mesurer recherches évitées et RAM ajoutée.

### P10 — Structures natives et allocations

Après P08 et P09, analyser les échappements par site de création. Spécialiser les champs dont le type est démontré, dimensionner les tableaux connus et éliminer les objets temporaires sans identité observable. Prévoir le marquage GC, la sérialisation et une représentation générique cohérente pour les objets exposés à du code dynamique. Tester cycles, partage, fermetures survivantes, état restauré et mutations tardives. Produire un bilan par classe d’objet avec octets vivants et pic de pile.

### P11 — Choix de compilation par cible

Comparer les options de taille et de vitesse, avec et sans LTO. Séparer fonctions fréquentes et rares seulement après mesure. Tester le PGO sur un corpus distinct de celui de validation. Contrôler que les options atteignent les unités générées et inspecter le binaire lié. Comparer PC, META, Pokitto, ESPboy et AKA selon les outils disponibles. Documenter les cibles non vérifiées et conserver un réglage reproductible sans profil.

### P12 — Rendu logiciel

Pas d’étape Vulkan : l’écran fait 128 × 128 et le jeu lit ses pixels (`pget`), il reste dessiné au CPU. La présentation PC passe par la fenêtre et le shader communs.

Mesurer séparément map, sprites, remplissages et conversion de palette. Préclasser les ressources immuables par couleurs utilisées et zones vides. Spécialiser le cas 8 × 8 sans retournement puis les lignes opaques. Conserver le chemin général pour découpe, caméra, transparence, changements de palette et données mutables. Tester les deux alignements de demi-octets, les quatre bords, le retournement et les changements de palt. Comparer écran et palette avant présentation.

### P13 — Affichage et transfert META

Mesurer calcul, conversion, attente SPI et audio séparément. Évaluer deux tampons de lignes, leur propriété pendant le DMA et la synchronisation avec les opérations LCD communes. Éviter la réécriture de pixels encore lus. Vérifier mémoire disponible, fin de transfert, menu, sauvegarde, reprise, absence de déchirure et continuité audio. Rapporter les délais à 30 et 60 Hz. Distinguer modèle gm0 et vérification physique. Ne pas généraliser à un autre bus sans mesure.

### P14 — Compatibilité mémoire et API

Générer l’inventaire par cartouche des primitives utilisées, reconnues et absentes. Définir les zones partagées avant de traiter peek, poke, memcpy, memset, reload, mset, sset et fset. Comparer mémoire entière sur PC et pages modifiées à la demande sur console. Invalider les données précalculées de P12 et sauvegarder les pages sales. Tester recouvrements, limites et lecture après écriture par plusieurs API. Vérifier la cohérence avec P03n. Traiter ensuite dessin, texte, son et fonctions Lua manquantes par lots indépendants avec oracle et tests dédiés. Documenter les limites techniques restantes.

### P15 — Validation et choix du mode par défaut

Rejouer les scénarios synthétiques et réels sur les deux modes, en incluant au moins une combinaison de toutes les transformations retenues. Vérifier les états dans chaque binaire, les entrées, la fenêtre commune, le son et les budgets mémoire. Publier par cible les écarts, les fonctions restant génériques et les commandes de reproduction. Activer le mode spécialisé par défaut uniquement sur les cibles validées. Conserver l’option fidèle et un test continu qui exerce les deux chemins.
