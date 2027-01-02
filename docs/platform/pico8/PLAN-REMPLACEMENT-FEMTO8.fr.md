# PICO-8 — Plan de remplacement total de femto8 (Lua → C direct)

Décidé par le propriétaire le 1er janvier 2027. État : **F0 figée sur le corpus disponible, F1 validée sur le corpus disponible, F2 et F3 validées sur hôte, F4 et F5 validées sur hôte, F6a et F6e faites, F7, F8, F9 et F10 faites le 2 janvier 2027**. Les deux dépôts se construisent sans femto8. F6b à F6d sont faites le 2 janvier dans leur partie rentable ([F6b-d](JOURNAL.fr.md#f6bcd)) ; le reste, plafonné par la mesure, n'est pas écrit. Voir [audit du C émis, mesures et tests](AUDIT-FEMTO8.fr.md).

Le jeu actuel est déjà compilé en C sans interpréteur. La nouvelle chaîne doit aussi supprimer le coût dynamique évitable dans le jeu. Les deux objectifs se vérifient séparément.

## But et critère de fin

La chaîne va du source PICO-8 au C, avec notre propre code. Le plan est terminé quand tout ceci est vrai :

- m0boy et deepeel se construisent et passent leurs tests sans dépôt `../femto8` (`FEMTO8_DIR` supprimé) ;
- il n'y a plus ni bytecode Lua, ni bibliothèque Lua, ni machine virtuelle, même à la conversion ;
- les deux projets ne livrent plus de code ni de données issus de femto8 ;
- chaque cartouche qui marche aujourd'hui donne les mêmes écrans et le même état, image par image ;
- le code produit ne coûte pas plus d'instructions par image qu'aujourd'hui, et le film de Celeste tient 30 images par seconde sur META.

## Ce que femto8 fournit aujourd'hui (relevé du 1er janvier 2027)

| Élément | Où | Remplacement |
|---|---|---|
| Lecture `.p8` et `.p8.png`, décompression (`p8_parser.c`, `lexaloffle/`) | conversion | F1 |
| Décodage PNG (`lodepng/`) | conversion | F1 |
| Lexer, analyseur, générateur de bytecode (Lua 5.2 modifié) | conversion | F2 à F4 |
| `p8c.c` : traduction et optimisations écrites sur le bytecode (`lopcodes.h`, `Proto`) | notre code | F5, F6 |
| Fonctions d'API écrites en Lua (`lua_api.h`) | compilées dans le jeu | F7 |
| `fix32.h`, porté de `z8::fix32` | runtime | F8 |
| `p8_font.h` : table `font_map` identique octet pour octet à `data/pico_font.h` | runtime | F8 |
| `p8gfx.c`, `p8lib.c`, `p8_audio.c`, écrits d'après femto8 | runtime | F8 |
| Référence des tests (`pico8_desync`, `pico8_random`, `pico8_api`, `pico8_lib`, `pico8_capture`, `test_pico8_e2e`) | tests | F0, F9 |

`trigtables.h` vient de ZEPTO-8 (WTFPL), pas de femto8 : il reste, avec son avis.

## Règles

- Écrire d'après les spécifications publiques : manuel PICO-8, manuel de référence Lua 5.2, descriptions publiques du format de cartouche. Ne pas ouvrir les sources de femto8 ni de z8lua pendant l'écriture. Le runtime actuel ayant été écrit en les lisant, les parties listées en F8 sont à réécrire, pas à retoucher.
- Conserver le témoin exécutable isolé jusqu’à F9 inclus. La nouvelle chaîne se construit seule dès F5. Retrait définitif en F10.
- L'ancienne chaîne reste sélectionnable jusqu'à la parité ; aucun repli automatique de la nouvelle vers l'ancienne.
- Aucune cartouche réelle, ni trace qui en est tirée, dans les dépôts.
- Toute divergence passe par `deepeel desync`, avec la règle d'enrichissement habituelle.

## Étapes

Une étape est validée quand son contrôle passe et que le journal le consigne.

### F0 — Figer la référence

**Optimisation continue demandée le 1er janvier.** À chaque lecture de code présent dans le binaire livré, examiner les coûts et les possibilités de suppression, de spécialisation ou de mutualisation. Préserver la référence F0 avant toute modification. Pour chaque changement candidat, comparer les variantes avec et sans la passe, vérifier le code lié et les traces, puis consigner vitesse, taille et mémoire selon F0c. Garder les optimisations démontrées et documenter les compromis. Les outils de capture restent hors firmware.

**F0a — rendre les mesures fiables.** [Validée sur hôte](JOURNAL.fr.md#f0a). Corriger le double compte de p8c et remplacer la déduction des chemins par lecture du C par des compteurs explicites (voir audit). Exiger une addition comptée une fois, les profils précis et spécialisé de Celeste lisibles et les gardes testées dans les deux sens. Séparer exécutable instrumenté et binaire chronométré. Préserver une copie identifiée de la chaîne initiale.

**F0b — contrat de comparaison.** Versionner les domaines DSY4 et les identités logiques avant de changer de frontal. Comparer les domaines communs à femto8, plus PCM et état logique entre natifs. Vérifier sauvegarde et reprise à plusieurs images, dont une suspension. Injecter une faute synthétique par domaine et vérifier la première trame signalée par desync. Archiver révisions, options, empreintes, graine, entrées, cadence, durée, budget mémoire, échecs et exclusions motivées. Distinguer une incompatibilité historique d’une régression.

#### F0b.1 — Contrat DSY4 sur hôte

Utiliser `python3 -B tools/pico8_compare.py A.dsy B.dsy` entre natifs. Ajouter `--femto` si l’un des deux producteurs est l’oracle historique. La commande exige chaque bloc de la liste applicable via `deepeel desync --domain`. Sans liste, une égalité peut porter uniquement sur l’intersection des blocs. Les traces F0a sans version restent des témoins historiques à régénérer. Le contrôle vérifie l’égalité des révisions entre les deux traces, sans imposer une révision absolue. Vérifier aussi la durée annoncée.

Chaque trame porte un octet de révision par domaine, initialement 1, dans l’ordre suivant. Incrémenter l’octet concerné si le sens, le format ou les identités changent. Le conteneur DSY4 reste inchangé.

| Bloc de versions | Domaines dans l’ordre | Représentation v1 |
|---|---|---|
| `p8_schema` | input, screen, palette, rng, fps | Boutons sur 2 octets petit-boutistes, écran compact de 8 192 octets, palettes dessin puis écran de 16 octets chacune, deux mots RNG de 32 bits petit-boutistes, cadence sur un octet |
| `p8_native` | audio, logic, gc_roots | PCM 8 bits à 22 050 Hz découpé aux bornes absolues, graphe logique après GC éventuel, contrôle des racines avant GC périodique |

Le contrôle rapide `python3 -B tests/pico8_desync.py --contract-only` doit localiser les dix fautes à la trame 302, rejeter une référence sans blocs natifs en mode natif et accepter la comparaison commune. Le contrôle complet sans option ajoute les suspensions et le GC forcé.

#### F0b.2 — Identités logiques sur hôte

Régénérer les projets avec p8c avant capture. Le bloc `p8_native` vaut désormais **1, 2, 2**. La version audio et les domaines communs sont inchangés. L’ancien ordre de sauvegarde et les indices de fonctions de v1 ne sont plus un contrat. Les tables de diagnostic n’existent que sous `P8_CAPTURE_IDENTITIES`.

- `logic` v2 parcourt les globales mutables par nom (octets comparés par strcmp), puis le graphe en largeur. Chaque nom est précédé de sa longueur sur 32 bits petit-boutistes. En mode environnement explicite, les deux racines synthétiques sont `@env` et `@main`. Les clés scalaires restent triées, les clés objets gardent leur ordre d’itération.
- Une fonction est identifiée par son rang dans le parcours préfixe de l’arbre lexical, racine 0, enfants dans l’ordre du source. Le prochain frontal devra préserver ce rang avant toute suppression ou duplication de fonctions, y compris pour le prélude. Les captures sont triées par nom avant de numéroter leurs références partagées. Une capture anonyme ou ambiguë provoque un échec. Les primitives sont identifiées par leur nom PICO-8 (premier nom dans l’ordre lexical pour une même adresse).
- `gc_roots` v2 suit le même tri des globales, un octet par liaison, zéro sans omission, sinon type du pointeur oublié. Une liste vide émet un zéro. L’ordre de sauvegarde du jeu ne change pas.
- La comparaison porte sur les objets accessibles par ces racines. Un thread expose sa table et les valeurs accessibles par ses arêtes. Les piles C et Val, les continuations internes et les temporaires absents du graphe ne sont pas comparés intégralement. Tester la reprise dans le binaire d’origine et comparer toute la suite des trames. La preuve reste limitée aux scénarios rejoués.
- `python3 -B tests/pico8_identities.py` vérifie la permutation équivalente, les trois témoins négatifs et l’absence des tables dans le jeu. Une évolution du générateur peut nécessiter d’adapter les transformations de la fixture. La capture elle-même utilise les tables du générateur.

**F0c — corpus.** [F0c.1 validée sur hôte](JOURNAL.fr.md#f0c1) avec `python3 -Bu tools/pico8_corpus.py`. Pour les comparaisons indépendantes, fournir `--frames N` à pico8_compare.py afin de refuser un préfixe commun trop court. [F0c.2 validée sur hôte](JOURNAL.fr.md#f0c2) avec `python3 -Bu tests/pico8_synthetic.py` et `python3 -Bu tests/pico8_desync.py`. Les 39 sources et 126 traces sont contrôlées par les empreintes de `tests/pico8_f0.json`. [F0c.3 validée sur hôte](JOURNAL.fr.md#f0c3) avec `python3 -Bu tests/pico8_reader.py`. En F1, refuser notamment truncated.p8 malgré son acceptation historique et tester les deux compressions séparément. [F0c.4a validée sur hôte](JOURNAL.fr.md#f0c4a), [instructions des 45 scénarios](F0-instructions.csv) dans les deux modes. [F0c.4b mesurée sur META à la liaison](JOURNAL.fr.md#f0c4b), [74 firmwares liés et huit dépassements RAM](F0-meta.csv). [F0c.4c validée sur hôte](JOURNAL.fr.md#f0c4c), [coûts des rappels de mise à jour et de dessin](F0-phases.csv). [F0c.4d mesurée sous gm0](JOURNAL.fr.md#f0c4d), [transfert DMA à palette standard](F0-lcd.csv). [Chronométrage physique de Celeste fast](F0-lcd-meta.csv) sur 360 images, fidélité des pixels contrôlée sous gm0 seulement. [F0c.4e mesurée sous gm0](JOURNAL.fr.md#f0c4e), [piles, tas et allocations](F0-memory.csv). Budgets de comparaison à jeu et mode constants, préserver au minimum la marge de pile mesurée et ne pas augmenter flash, RAM statique, pic Val, pic après collecte ni nombre de collectes sans gain justifié. Conserver les capacités actuelles. [F1a validée sur le corpus texte](JOURNAL.fr.md#f1a), lecteur autonome par défaut dans m0boy 1ee2b529, 246 fichiers générés identiques. [F1b validée sur hôte](JOURNAL.fr.md#f1b), extraction autonome dans m0boy 69a573dc, huit PNG vérifiés et 28 refus. [F1c validée sur le corpus disponible](JOURNAL.fr.md#f1c), m0boy 1a5725b2 lit les PNG par défaut, 30 fichiers identiques et 14 flux invalides refusés. Suite F2a, isoler la lecture des littéraux 16.16 décimaux, hexadécimaux et binaires et comparer les bits au compilateur témoin sur fractions, limites et erreurs. Garder les quatre cartouches refusées comme tests de la spécialisation des écritures.

Avant de toucher à la chaîne : enregistrer avec l'ancienne les écrans et l'état, image par image, pour toutes les cartouches locales, les scénarios de `pico8_desync` et des programmes à graine fixe. Les traces des cartouches synthétiques vont dans le dépôt sous forme d'empreintes ; les autres restent locales. Relever aussi, par cartouche, les instructions par image et la taille du firmware META.

**Contrôle :** deux enregistrements successifs sont identiques par scénario et mode. Figer aussi les sorties du lecteur et les erreurs avant F1. Pour les performances, répéter les mesures appariées à options identiques, publier médiane, dispersion et pires images, isoler logique, rendu, audio et transfert. Comparer text, rodata, data, bss, firmware lié, pics de pile C et Val, tas après GC, allocations et marge RAM par cible. Fixer les budgets par cible à partir de F0. Un résultat bruité reste à confirmer.

### F1 — Lecteur de cartouches

Texte `.p8` (sections et `#include`), `.p8.png` (stéganographie, PNG via zlib ou lodepng d'origine avec son avis), décompression des deux formats de code.

**Contrôle :** image mémoire et source Lua identiques octet pour octet à ceux de l'ancien lecteur sur tout le corpus ; entrées tronquées ou corrompues refusées sans plantage.

### F2 — Lexer du dialecte

Nombres 16.16 (décimaux, hexadécimaux et binaires, avec partie fractionnaire), `!=`, affectations composées, `\`, `^^`, `<<>`, `>><`, `>>>`, `@ % $`, `?`, glyphes P8SCII, `if` et `while` courts (qui dépendent de la fin de ligne).

**Contrôle :** un cas de test par construction, y compris les cas ambigus (`%`, fin de ligne, `?`).

[Validée sur hôte](JOURNAL.fr.md#f2) avec `python3 -B tests/pico8_lex.py --witness` (sans `--witness`, le test ne dépend pas de femto8).

### F3 — Analyseur vers arbre syntaxique

Grammaire Lua 5.2 complète (priorités, `goto`, varargs, appels de méthode, affectations multiples) et ajouts PICO-8. Erreurs avec ligne et colonne.

**Contrôle :** tout le corpus est accepté ; les programmes à graine sont relus ; les sources invalides sont refusées avec la bonne ligne.

[Validée sur hôte](JOURNAL.fr.md#f3) avec `python3 -B tests/pico8_parse.py --witness`.

### F4 — Portées et représentation intermédiaire

Locales, upvalues, capture par boucle, `_ENV`, constantes. Représentation intermédiaire à registres virtuels, typable, indépendante du bytecode Lua, affichable pour le débogage.

Construire dès F4 les blocs et arêtes de contrôle, définitions uniques (SSA ou équivalent), jonctions, cellules capturées et effets explicites. Distinguer lecture, écriture, allocation, appel inconnu, erreur et suspension. Conserver origine source, ordre des effets et identifiant stable de chaque site. Prévoir les points de reprise et les racines GC avant l’émission.

**Contrôle :** tests de portée et de fermetures ; ordre d'évaluation vérifié contre les traces de F0.

F4a, portées et fermetures, [validée sur hôte](JOURNAL.fr.md#f4a). [F4b, représentation intermédiaire, validée sur hôte](JOURNAL.fr.md#f4b).

### F5 — Émission C générique

Équivalent de `--meta-precise` sur la nouvelle représentation : tables, métatables, fermetures, retours multiples, appels terminaux, coroutines (reprise au milieu d'une fonction), sauvegardes d'état.

**Contrôle :** tous les scénarios de F0 identiques, en normal et sous `P8_GC_STRESS`, reprise comprise.

[Validée sur hôte](JOURNAL.fr.md#f5) : `p8_emit.c` sur le runtime `p8rt` actuel, `tests/pico8_emit.py`.

### F6 — Spécialisations

**F6a — parité.** Reporter sur la nouvelle représentation : registres numériques, vivacité, fusion des lectures, boucles de saut, champs à emplacement, méthodes, sites de profil (`pico8_sites`). L'arbre donne des informations que le bytecode perdait (boucles, portées) : les ajouter seulement avec une mesure.

**F6b — types réels.** Calculer jusqu’au point fixe les types possibles de chaque définition et de chaque résultat, y compris les tuples. Distinguer inaccessible, nil, booléen, fixe, chaîne, table par site, fonction par cible, thread et inconnu. Suivre constantes, présence de champ et plages quand sûres en 16.16. Affiner sur les branches, unir aux jonctions, élargir les boucles. Résumer arguments, retours, écritures et suspensions par fonction, récursion comprise. Invalider les faits affectés par alias, captures modifiables, appels inconnus, métatables et reprise. Le profil choisit où investir. Seules une preuve ou une garde autorisent la spécialisation.

**F6c — C scalaire.** Émettre locales, paramètres et retours bruts en fix32_t ou booléen quand prouvés. Garder les conversions vers Val aux frontières dynamiques, GC et sauvegarde. Sur un site fréquent incertain, tester une fois les hypothèses stables puis exécuter le chemin rapide ou le C générique au même point, sans répéter d’effet. Éliminer copies, tags et tests redondants. Vérifier le C et le code machine sur les sondes de l’audit.

**F6d — données et appels.** Prioriser les champs fréquents. Prouver forme, présence et type séparément. Spécialiser tableaux denses et champs stables, puis supprimer les allocations locales sans échappement ni identité observable. Préserver les alias et les racines. Résoudre cibles uniques et primitives, générer des signatures typées internes et conserver un adaptateur dynamique là où nécessaire. Réserver les cadres de reprise aux fonctions potentiellement suspendables. Limiter les variantes par fonction selon le gain et le coût liés.

**F6e — taille.** Mutualiser les chemins froids, éliminer code et API inaccessibles, comparer optimisation taille, vitesse et LTO sur chaque cible. Mesurer chaque passe activée puis désactivée. Écarter une variante dominée en vitesse et mémoire. Pour tout compromis publier gain et coût, garder les plafonds de F0 et la cadence. Refaire ces contrôles après F7 et F8.

**Contrôle :** mêmes traces qu'en F5 ; instructions par image inférieures ou égales à F0 pour chaque cartouche ; budgets F0 respectés et tests discriminants de l’audit validés. Rapporter séparément preuves statiques, succès des gardes et passages génériques pondérés par les visites.

### F7 — API écrite en Lua

Figer dès F0 les entrées avec préambule comme fixtures locales de transition pour F5 et F6. La nouvelle chaîne doit pouvoir les lire sans dépendance externe. Réécrire `all`, `foreach` et les autres définitions de `lua_api.h`, soit en natif avec suspension, soit en Lua écrit par nous et compilé par la nouvelle chaîne.

**Contrôle :** scénarios d'API : suppression pendant le parcours, trous, `yield` dans la fonction appelée.

### F8 — Runtime sans dérivé

`fix32.h` réécrit d'après la définition du 16.16 de PICO-8, avec essais aux bornes (débordements, division par zéro, décalages). Police reprise d'une source officielle dont la licence est vérifiée (Lexaloffle annonce la police sous CC-0 : à confirmer avant reprise). `p8gfx.c`, `p8lib.c`, `p8_audio.c` : relire fonction par fonction et réécrire ce qui suit femto8.

**Contrôle :** traces de F0 identiques ; banc de vitesse sans recul.

### F9 — Nouvelle référence des tests

Les tests comparent aux empreintes figées en F0, au mode précis contre le mode spécialisé, et à des sorties attendues écrites d'après le manuel. Après retrait de femto8, il n'y a plus de référence exécutable indépendante : seul le vrai PICO-8, si le propriétaire le fournit, peut trancher un comportement nouveau.

**Contrôle :** tous les tests PICO-8 passent sans `../femto8`. Comparer la liste attendue à CTest, refuser les omissions et sauts silencieux. Vérifier le banc par itération utile et la capture indépendante du format du C. Conserver des résultats attendus indépendants pour chaque cas limite.

### F10 — Retrait

Vérifier l’inventaire de provenance de l’audit et les projets régénérés. Après remplacement de tous les éléments concernés, supprimer `FEMTO8_DIR`, l'ancienne chaîne, `LICENSE-femto8.txt`, `pico8_vs_femto.py` et le mode femto8 de `pico8_capture.py` ; mettre à jour les documents et les avis de licence.

**Contrôle :** construction et suites complètes des deux dépôts depuis une machine sans femto8 ; recherche de « femto8 » limitée au journal et à ce plan ; film de Celeste sur META.

## Bilan du 2 janvier 2027

[F8](JOURNAL.fr.md#f8), [F9b](JOURNAL.fr.md#f9b) et [F10](JOURNAL.fr.md#f10) : le dessin, la bibliothèque et l'audio sont réécrits en salle blanche, les essais comparent à des empreintes figées, l'ancienne chaîne est retirée. Les écarts voulus avec l'ancien runtime sont listés dans l'entrée F8.

[F6b à F6d](JOURNAL.fr.md#f6bcd) : nombres prouvés dans chaque fonction, locales `fix32_t`, appel direct des primitives. -1,2 % d'instructions, flash -2 192 o sur META, cadence du niveau inchangée, titre -1,2 % ; `bench_pico8` 31,42 -> 18,21 (l'écart de +1,6 % est levé). Pics Val sous F0.

| reste de F6 | plafond mesuré | état |
|---|---|---|
| types interprocéduraux, paramètres et retours bruts | environ 1,1 % (tous les tests arithmétiques et de comparaison) | non écrit |
| forme et type des champs | 1,7 % ; une garde coûte le test actuel, seule une preuve sur tout le tas gagnerait | non écrit |
| tableaux denses | 0,12 % pour 240 o de flash | essayé, rejeté |
| allocations sans échappement | ramasse-miettes environ 1,1 % | non écrit |
| appel direct des fonctions Lua | non isolé (`p8_call` : 4,7 % avant, primitives comprises) | non écrit |
| cadres de reprise par fonction | aucune cartouche locale à coroutines | non mesuré |

Budgets F6 mesurés : nombre de collectes égal à F0, pics Val sous F0 ; dans Practice, pic après collecte 7 112 o et marge de pile 640 o restent moins bons que le mode fast de F0 (6 444 et 808), comme avant ce travail.

Après le bilan ([détail](JOURNAL.fr.md)) : globales écrites une fois en ROM, records raccourcis. Restent, sans cartouche qui
les réclame aujourd'hui : les boucles de rejet de `p8c` (à mesurer avant de porter) et les variables C dans les
cartouches à coroutines pour les valeurs non vivantes à travers une suspension.

Runtime optimisé sur un banc de plusieurs cartouches ([journal](JOURNAL.fr.md), 2027-01-02). Prochaine mesure utile :
un corpus de vrais jeux tenant dans 32 Ko, le corpus actuel étant surtout fait de cartouches de test.

## Risques

- **Sémantique des nombres** : pliage de constantes et littéraux doivent arrondir comme aujourd'hui.
- **Coroutines** : la reprise au milieu d'une fonction contraint la forme du C émis ; à concevoir en F5 dès le départ.
- **Optimisations** : elles représentent une grande part de `p8c.c` et dépendent de la disposition des registres du bytecode.
- **Cartouches en échec aujourd'hui** (Desert Drift manque de mémoire avec un tas de 64 Kio, par exemple) : les noter en F0 pour ne pas les confondre avec des régressions.
