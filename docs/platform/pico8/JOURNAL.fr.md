# PICO-8 — Journal d’implémentation

[Plan permanent et prochaine action](PLAN.fr.md)

## 2026-12-28 — P00 — Audit initial et mise en place du suivi

Base documentaire deepeel `59225a3b`, sources m0boy inspectées à `3933103d`. L’audit a utilisé le générateur local existant `../m0boy/build-ws/bin/m0recomp`. Sa révision de construction et celle de femto8 restent à confirmer par une reconstruction. Aucun changement de code intégré.

### Mesures exploratoires

Cartouche Celeste originale, cible desktop, hôte x86-64, GCC 16.2.1, 30 000 trames avec `--buttons 18`. Sans fenêtre, transfert LCD ni demande de rendu audio. Le harnais appelle le GC toutes les dix trames. La comparaison de temps porte sur le processus entier.

- 97 fonctions, 110 globales et 76 chaînes. Dans le C émis, 584 lectures p8_gets_p, 379 écritures p8_set_p et 378 appels p8_call. Dans le désassemblage O2 avec LTO, 582 sites vers p8_get_str et 376 vers les variantes de p8_call.
- Profil gprof instrumenté, 26 628 285 appels de p8_get_str (18,48 % du temps propre échantillonné), 5 929 507 de p8_gfx_sprite (16,30 %), 8 676 311 entrées dans alloc_buf_try (9,78 %). Les entrées ne comptent pas les allocations réussies. Échantillonnage court, à confirmer sur d’autres parcours.
- Pic vivant échantillonné de 22 176 octets dont 13 968 de nœuds associatifs. Pile de valeurs à 54 sur 72. Hôte à valeurs de 16 octets, tas de 65 536 octets. Ces résultats ne dimensionnent pas la META.
- Trois essais par variante avec LTO. Médianes O2 de 1,183 s et Os de 1,492 s. Sections text de 223 019 et 198 312 octets. Empreinte finale commune `0f0b796f`.

Pour reproduire après la génération P01, depuis le répertoire du projet généré, dans une sortie neuve et avec les mêmes sources C que lors de l’audit :

```bash
cmake -S host -B prof -G Ninja -DCMAKE_C_FLAGS="-pg -DP8_STACK_STATS"
cmake --build prof
./prof/celeste_host --frames 30000 --buttons 18
gprof -b prof/celeste_host
for opt in O2 Os; do
    gcc "-$opt" -flto -fno-pie -no-pie -DP8_HEAP_BYTES=65536 -DP8_STACK_STATS -Isrc host/p8_host.c src/*.c -lm -o "$opt"
    size "$opt"
done
P8_STATS=1 ./O2 --frames 30000 --buttons 18
objdump -d O2
```

### Prototype P04 non intégré

Dans une copie temporaire de p8rt.c, parcours des blocs libres depuis imm_free via FREE_NEXT au lieu du balayage de la région fixe. La liste étant décroissante en adresse, accepter aussi une taille égale au meilleur candidat conserve le choix de l’adresse la plus basse. Vérifier cet invariant avant intégration.

Quatre essais alternés en secondes. Témoin 1,192 / 1,184 / 1,192 / 1,201. Candidat 1,184 / 1,158 / 1,174 / 1,164. Gain médian observé proche de 1,9 %, à confirmer. Section text réduite de 48 octets. Même pic vivant, 3 553 collectes, même empreinte finale et 1 000 captures écran identiques espacées de 30 trames. Les trames intermédiaires, l’audio et ARM restent à vérifier. Aucun diagnostic de divergence effectué.

### Suite

P01 à faire. Lors de la rédaction, vérification dans le CMake de m0boy de l’option BUILD_TESTS, de la condition TARGET p8c et du nom du test. Aucun test de recompilation relancé pour cette étape documentaire.

## Modèle pour les prochaines entrées

- Date, étape, statut et périmètre.
- Révisions deepeel, m0boy, femto8 et outils, changements locaux.
- Hypothèse, modification et option de retour au témoin.
- Répertoire, commandes, cible, entrées, graine, durée et artefacts.
- Tests exécutés, ignorés ou en échec, première divergence éventuelle et référence desync.
- Mesures avant et après, limites de validité, décision et prochaine vérification reportée dans le plan.

<a id="p01"></a>
## 2026-12-28 — P01 validée — Référence reproductible

Depuis deepeel `59225a3baf814578a0848f388c852479b3764028` avec documentation et script locaux, m0boy `3933103d7521d23042c3c1417a08f098d7f05365`, femto8 `f9e5097c882d0c9203616689f3de5531e0597c43`. Aucun changement des sources de ces deux dépendances. CMake 4.4.4, générateur construit avec Clang 23.1.1, harnais GCC 16.2.1 en Release O3, LTO, x86-64-v3, P8_STACK_STATS et tas de 65 536 octets. ARM GCC PlatformIO 7.2.1.

Commandes de construction et CTest de P01 dans le [plan](PLAN.fr.md), avec `-j 10` à la construction. La première tentative de lancement du script a précédé la fin de l’édition de liens. Reprise après construction. Premier CTest bloqué en écriture dans le cache PlatformIO du compte, puis relancé avec accès au cache. Test 150 réussi en 13,61 s, sans saut. Journaux locaux sous `output/pico8/build.log` et `output/pico8/ctest.log`.

- Cartouche synthétique existante, hash femto8 enregistré `fd15b7d6` à 600 trames, exécution continue et reprise à 300, avec et sans GC forcé.
- META, production du firmware vérifiée par le test PlatformIO. Pokitto, GCC 80 712 octets et Clang 91 196 octets, sommes de contrôle, vecteurs et limite du chargeur vérifiés. Aucune exécution physique.
- Nouveau script `tools/pico8_baseline.py`, deux générations indépendantes, chacune exécutée deux fois par scénario avec graine initiale 0. La fixture mixed exerce une fermeture, les arguments variables, les types mixtes, les mutations et le dessin. Durée WAV de 10 s pour 600 trames, cohérente avec 60 Hz. Ce contrôle ne juge pas la fidélité sonore.

```bash
python3 tools/pico8_baseline.py
python3 tools/pico8_baseline.py >output/pico8/repeat.log
diff -u output/pico8/p01.7vkrxum6/results.txt output/pico8/p01.411j1cnk/results.txt
```

Aucun écart entre les deux fichiers. Chaque répertoire conserve les empreintes des cartouches, les commandes, les versions et les statistiques dans commands.log. Les entrées variées sont la constante INPUT du script.

| Cas | Trames | Hash final | GC | Pic vivant échantillonné en octets | Pile Val |
|---|---:|---|---:|---:|---:|
| mixed, varié | 600 | 5686edeb | 60 | 64 | 8 |
| Celeste, varié | 600 | 175e090b | 62 | 23 912 | 54 |
| Celeste, boutons 18 | 30 000 | 0f0b796f | 3 553 | 22 176 | 54 |
| Practice Mod, varié | 600 | 6233ee29 | 64 | 23 568 | 54 |

Le parcours varié de Celeste atteint un pic supérieur de 1 736 octets au parcours long. Conserver les deux pour les prochains essais. Les captures espacées de 30 trames établissent la répétabilité aux points observés. La comparaison de chaque trame avec un oracle indépendant relève de P02. Pause avant P02.

<a id="p02"></a>
## 2026-12-28 — P02 — Captures DSY4 sur hôte Linux

Mêmes révisions que P01, deepeel `59225a3b`, m0boy `3933103d`, femto8 `f9e5097`. Ajouts locaux dans deepeel uniquement. GCC 16.2.1, producteur natif O2 et oracle femto8 O0. Le pilote de test utilise le runtime du projet desktop et le lecteur de scripts du harnais. Les deux producteurs écrivent via libdsy4. Le comparateur existant sait localiser les différences. Aucun diagnostic par comparaison manuelle de dumps.

- `tools/pico8_capture.py` compile le pilote `tools/pico8/capture.c` en temporaire. Pas de modification des projets générés. Le mode femto8 utilise le lecteur, le Lua et les callbacks de femto8, avec graine 0, sans fenêtre ni attente. Les options de réduction de lodepng du Makefile échouaient en compilation directe, le pilote compile donc la bibliothèque complète. Le pilote fournit la chaîne de version normalement liée avec main.c.
- Premier essai de Celeste interrompu par SIGSEGV avant capture. Le débogueur local n’a pas pu utiliser ptrace. L’initialisation explicite de la file audio de femto8 et le mixage synchrone à 44 100 Hz ont permis l’exécution. Ce PCM reste exclu de la comparaison avec le natif à 22 050 Hz.
- `tools/pico8/logic.h` sérialise par parcours en largeur les globales de p8_gen_state_globals, tables, fermetures et cellules capturées. Les références partagées et les cycles utilisent des numéros de première visite, les clés scalaires sont triées. Les clés objets gardent l’ordre d’itération observable. Aucun pointeur écrit. La comparaison suppose le même ordre de globales, de prototypes et de primitives. À conserver ou à remapper lors de P05. La taille du bloc logique est bornée à 1 Mio avec erreur explicite. Le pilote utilise les structures internes du runtime et recompilera les projets candidats avec ses propres options.
- Restauration native dans le même processus après 301 trames, avec exécution d’une trame supplémentaire avant rechargement. Comparaison sur la totalité des 600 trames, y compris les blocs audio et logique. Les captures n’évaluent ni les performances du jeu ni la portabilité des fichiers d’état.

Commandes depuis deepeel, avec les projets P01. Le test autonome utilise une variante synthétique comportant notamment un cycle, deux tables de même contenu et une référence partagée.

```bash
python3 -B tests/pico8_desync.py
d=output/pico8
run="$d/p01.7vkrxum6"
for name in celeste celeste_practice_mod; do
    python3 tools/pico8_capture.py "$run/$name" "$d/$name.dsy" --input 30:16:10
    python3 tools/pico8_capture.py "$run/$name" "$d/$name-reload.dsy" --input 30:16:10 --restore-at 301
    build/deepeel desync "$d/$name.dsy" "$d/$name-reload.dsy"
    python3 tools/pico8_capture.py "$run/$name" "$d/ref-$name.dsy" --input 30:16:10 --femto ../femto8 --cart "../m0boy/roms/pico8/Celeste/$name.p8.png"
    build/deepeel desync "$d/ref-$name.dsy" "$d/$name.dsy"
done
```

Résultats validés sur hôte. Sur mixed à 60 Hz, Celeste et Practice Mod, les cinq domaines communs avec femto8 concordent à chacune des 600 trames. Les sept domaines natifs concordent entre exécution continue et reprise. Les fichiers de référence réels ont été nommés localement femto-celeste.dsy et femto-mod.dsy. Le script ci-dessus normalise leurs noms pour la reproduction.

Le test autonome réussit. En ajoutant `100:16:1`, première différence du masque à la trame DSY4 101, octet 0, puis de l’écran à la trame 102, octet 0x0299. Le remplacement d’un alias est détecté dans logic à 102 malgré un écran identique. Un autre scénario provoque à 102 une modification de palette à 0x11, du RNG et du PCM, sans changement du framebuffer. Une différence attendue renvoie le code 1.

Pause avant P03. Prochaine vérification dans le [plan](PLAN.fr.md).

<a id="p03a"></a>
## 2026-12-28 — P03 en cours — Sites et passages sur mixed

deepeel `59225a3b`, m0boy `3933103d`, femto8 `f9e5097`. Changements locaux dans m0boy (p8c.c et docs/PICO8.fr.md) et deepeel (tools/pico8_capture.py, tests/pico8_sites.py et suivi). Première compilation en échec sur un double échappement des guillemets dans p8c, corrigé. Commandes depuis deepeel après configuration P01 et construction P02.

```bash
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_sites.py
python3 -B tests/pico8_desync.py
git -C ../m0boy diff --check
```

Sous Linux, P8_PROFILE_SITES ajoute une table et un compteur par instruction dans le C généré. Le test vérifie les symboles avec nm dans les deux modes, les indices au fil des fonctions et des commentaires d’instructions, les lignes Lua et les passages au PC 0. Sur mixed, 87 sites, 35 440 passages. Entrées de f0 à f5 dans l’ordre 1, 1, 600, 1, 600, 600. Ici f4 commence sur `t.x=step(1,2)` dans _update60. Cette identification ne se transpose pas aux autres cartouches. Les sept domaines DSY4 natifs concordent sur 600 trames avec et sans compteurs. Les passages mesurent le C atteint, y compris les éventuels marqueurs EXTRAARG. Aucun essai console ni mesure de vitesse.

Régression P02 réussie, y compris femto8, reprise et perturbations. Pause avant les compteurs de recherches et collisions.

<a id="p03b"></a>
## 2026-12-28 — P03 en cours — Recherches et collisions

Même base que P03a (deepeel `59225a3b`, m0boy `3933103d`, femto8 `f9e5097`). Diff local dans p8c.c, p8rt.c, p8rt.h et docs/PICO8.fr.md de m0boy, pilote tools/pico8_capture.py et test tests/pico8_sites.py de deepeel. Depuis deepeel, mêmes quatre commandes que P03a. Deux lancements anticipés de pico8_sites.py ont reçu PermissionError pendant l’édition de liens de m0recomp. Après construction, les deux tests et git diff --check réussissent.

P8_PROFILE_SITES compte les recherches dans hash_find et p8_get_str, même sans capacité, et les liens de collision suivis. Accès directs au tableau et réinsertions internes exclus. Les primitives héritent du site actif. Les retours ordinaires et terminaux restaurent le site précédent. Le test vérifie le contexte final, les sommes, les accès GETTABLE et SETTABLE et l’absence des symboles dans le témoin.

| mixed, Linux, 600 trames | Recherches | Liens suivis |
|---|---:|---:|
| Sites Lua | 6 592 | 5 172 |
| Hors appel Lua, pilote compris | 1 795 | 1 380 |
| Total runtime | 8 387 | 6 552 |

Les 87 sites cumulent toujours 35 440 passages. Les sept domaines DSY4 concordent à chaque trame entre témoin et profil. Régression P02 réussie. Le travail hors appel inclut la capture et ne mesure pas le jeu isolé. Aucune mesure console ou de vitesse. Pause avant le comptage des appels.

<a id="p03c"></a>
## 2026-12-28 — P03 en cours — Appels par site

deepeel `59225a3b`, m0boy `3933103d`, femto8 `f9e5097`. Mêmes fichiers locaux que P03b. Les statistiques par site deviennent P8SiteStats et p8_site_stats. Depuis deepeel, succès des commandes suivantes.

```bash
git -C ../m0boy diff --check
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
python3 -B tests/pico8_sites.py
```

| mixed, Linux, 600 trames | Lua direct | Lua indirect | Primitive directe | Primitive indirecte |
|---|---:|---:|---:|---:|
| Sites Lua | 0 | 601 | 0 | 2 400 |
| Hors sites | 1 | 1 201 | 0 | 0 |
| Ensemble | 1 | 1 802 | 0 | 2 400 |

Les 1 803 entrées Lua au PC 0 concordent avec les appels sur cette fixture. Hors sites, f0 est appelé directement, puis _init, _update60 et _draw passent par p8_call. Les quatre sites btn, cls, rectfill et pset donnent chacun 600 appels indirects. Le test vérifie les passages aux instructions d’appel et les sommes par catégorie. La classification porte sur le C émis avant optimisation. Aucune primitive directe émise à ce stade.

Sept domaines DSY4 identiques sur 600 trames, régression P02 réussie, compteurs précédents inchangés (87 sites, 35 440 passages, 8 387 recherches, 6 552 liens). Aucun essai console. Pause avant les allocations.

<a id="p03d"></a>
## 2026-12-28 — P03 en cours — Allocations réussies

deepeel `66efdc4e`, m0boy `4f1eb541`, femto8 `f9e5097`. Diff local dans p8rt.c, p8rt.h et docs/PICO8.fr.md de m0boy, tools/pico8_capture.py et tests/pico8_sites.py de deepeel. Depuis deepeel, succès de `git -C ../m0boy diff --check`, `cmake --build output/pico8/build --target m0recomp p8c`, `python3 -B tests/pico8_desync.py` et `python3 -B tests/pico8_sites.py`.

Les deux allocateurs comptent après succès, une seule fois après éventuelle reprise, avec les octets demandés avant minimum IMM_BYTES, alignement et en-tête. Les sommes par site et hors site retrouvent le total de chaque catégorie. Linux 64 bits, 600 trames, sept domaines DSY4 identiques avec et sans profil sur chacun des deux tests. Régression P02 réussie.

| Blocs / octets demandés | mixed | mixed avec tableau et concaténation dans _init |
|---|---:|---:|
| Str | 0 / 0 | 1 / 16 |
| Tab | 1 / 24 | 2 / 48 |
| Clo | 1 / 16 | 1 / 16 |
| UpV | 1 / 24 | 1 / 24 |
| Valeurs | 1 / 64 | 2 / 112 |
| Nœuds | 212 / 25 344 | 212 / 25 344 |
| Caractères | 0 / 0 | 1 / 3 |
| Total | 216 / 25 472 | 220 / 25 563 |

Écart ouvert sur une troisième variante. Insérer dans CART de tools/pico8_baseline.py juste avant `t.v=btn` la ligne `local extra={1,2,"a"..t.x}` dans _update60. Le témoin sans profil quitte avec code 2, « frame 10: attempt to concatenate a nil value ». Même erreur avec t.extra ou en séparant t.extra et t.label. Avec `local extra={1,2,"a".."b"}` dans _update60, « frame 10: table index is nil ». La variante validée place cette dernière ligne dans _init. Cause inconnue, aucune conclusion sur le GC. Pas de comparaison complète possible sur ces essais interrompus. Aucun essai console. Pause avant diagnostic avec desync.

<a id="p03e"></a>
## 2026-12-28 — P03 — Diagnostic des racines GC

deepeel `66efdc4e` puis `61dbed64` (producteur desync et tests), m0boy `4f1eb541` avec diff P03 inchangé, femto8 `f9e5097`. Hôte Linux. Depuis deepeel, `python3 -B tests/pico8_roots.py --expect-missing` et `python3 -B tests/pico8_desync.py` réussissent. La première commande génère les deux variantes, contrôle les intervalles 0, 1 et 10 et exige la divergence DSY4. Comparaison indépendante dans `d=output/pico8/p03e.Pinf` sur la variante locale de P03d (mixed.p8 et projet game, recréables avec la source case du test).

```bash
python3 -B tools/pico8_capture.py "$d/game" "$d/ref.dsy" --frames 10 --femto ../femto8 --cart "$d/mixed.p8"
python3 -B tools/pico8_capture.py "$d/game" "$d/game.dsy" --frames 10
build/deepeel desync "$d/ref.dsy" "$d/game.dsy"
```

Les cinq domaines communs concordent sur dix trames terminées. Le message « frame 10 » indique le compteur avant incrément, donc échec pendant la onzième trame. Pour chaque intervalle périodique de 1 à 12, arrêt au premier update suivant la collecte. Sans collecte périodique, 30 trames passent. Le domaine logic seul concordait encore après dix trames entre intervalles 0 et 10.

La lecture de p8c montre que la globale t remplace n_time. Elle est sauvegardée mais exclue du marquage comme les primitives immuables. Le nouveau bloc natif gc_roots compare les visiteurs de sauvegarde et de marquage avant collecte périodique. Chaque octet non nul donne le type de la référence au tas omise à cet indice de sauvegarde. Avec t renommé obj comme témoin, desync signale dès la trame 1 « gc_roots +0005 A=00 B=04 » (table), sept autres domaines identiques à cette trame. Ce contrôle porte sur les emplacements globaux, sans prouver la perte de toute référence indirecte. Aucune modification du GC. Pause avant correction du générateur.

<a id="p03f"></a>

## 2026-12-28 — P03 — Racines GC corrigées

deepeel `61dbed64`, m0boy `4f1eb541` avec diff P03 local, femto8 `f9e5097`. Dans m0boy, p8c.c partage désormais le prédicat has_global_slot entre déclaration, marquage et sauvegarde. Il inclut les primitives et constantes réaffectées. Documentation PICO8.fr.md actualisée. Depuis deepeel, sur hôte Linux avec la configuration P01, quatre commandes réussies.

```bash
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_roots.py
python3 -B tests/pico8_desync.py
python3 -B tests/pico8_sites.py
```

desync indique « identical over 600 frame(s) » entre t et obj avec allocation dans _update60. P02 passe, y compris reprise et perturbations. Compteurs sur mixed puis variante _init, respectivement 87 sites et 35 440 passages, 94 sites et 35 447 passages. Le test de racines exerce une primitive réaffectée. Aucune fixture dédiée aux constantes réaffectées ni mesure console à cette étape. Pause avant le profil GC.

<a id="p03g"></a>

## 2026-12-28 — P03 — Collectes par cause et par site

deepeel `61dbed64` avec modifications locales de tools/pico8/capture.c, tools/pico8_capture.py et tests/pico8_sites.py. m0boy `4f1eb541`, diff P03 local complété dans p8rt.c, p8rt.h, p8_host.c et docs/PICO8.fr.md. femto8 `f9e5097`. Depuis deepeel sur hôte Linux, tas de 65 536 octets.

```bash
python3 -B tests/pico8_sites.py
python3 -B tests/pico8_desync.py
python3 -B tests/pico8_roots.py
```

Les trois tests passent. Pour chaque ligne, deepeel desync trouve les 600 trames identiques avec et sans P8_PROFILE_SITES. La somme par site et hors site concorde pour chaque cause, et le total rejoint p8_gc_count. Les collectes périodiques sont hors site.

| Scénario | Périodiques | Pression mémoire | Stress | Total |
|---|---:|---:|---:|---:|
| mixed | 60 | 0 | 0 | 60 |
| Allocation dans _init | 60 | 0 | 0 | 60 |
| Allocation dans _update60, intervalle 0 | 0 | 1 | 0 | 1 |
| mixed avec P8_GC_STRESS | 60 | 0 | 216 | 276 |

Les symboles du profil sont absents du binaire normal selon nm. Mesures du pilote DSY4 sans restauration des compteurs, aucune mesure de durée ni de console. Pause avant les chemins génériques.

<a id="p03h"></a>

## 2026-12-28 — P03 — Chemins génériques du C émis

deepeel `61dbed64` avec diff local dans tools/pico8_capture.py et tests/pico8_sites.py, m0boy `4f1eb541` avec diff P03 inchangé depuis P03g, femto8 `f9e5097`. Depuis deepeel sur Linux, `python3 -B tests/pico8_sites.py` et `git diff --check` réussissent. Quatre comparaisons desync identiques sur 600 trames chacune avec et sans profil.

| Scénario | Sites classés | Passages |
|---|---:|---:|
| mixed | 24 | 12 603 |
| Allocation dans _init | 26 | 12 605 |
| Allocation dans _update60 sans GC périodique | 27 | 14 403 |
| mixed avec P8_GC_STRESS | 24 | 12 603 |

Sur les 87 sites et 35 440 passages de mixed, le profil distingue 3 600 lectures à clé chaîne constante, 600 autres lectures, 2 402 écritures, 3 001 appels et 3 000 opérations numériques. Les variantes exercent en plus CONCAT et SETLIST. Le test vérifie les indices classés contre les opcodes attendus et les passages contre SITE.

Le pilote classe les appels aux fonctions du runtime entre marqueurs P8_HIT dans le C généré. Il réutilise les passages existants, y compris les zéros. SETLIST compte une fois par instruction. Les accès directs aux globales sont exclus. Les comparaisons et longueurs sont reconnues mais non exercées ici. Cette attribution décrit le C émis avant optimisation du compilateur et ne mesure ni les branches internes des fonctions ni leur durée. Réexaminer ce classement si un site combine plusieurs chemins. Pause avant le bilan du corpus.

<a id="p03i"></a>

## 2026-12-28 — P03 — Bilan hôte du corpus P01

deepeel `61dbed64` avec diff P03 et nouveau tools/pico8_profile.py, m0boy `4f1eb541` avec diff P03g, femto8 `f9e5097`. Depuis deepeel, hôte Linux, configuration P01.

```bash
python3 -B tools/pico8_baseline.py
run=output/pico8/p01.0faqz8zj  # remplacer par le chemin imprimé
python3 -B tools/pico8_profile.py "$run"
```

P01 stable sur deux exécutions par scénario, empreintes écran finales dans l’ordre du tableau 5686edeb, 175e090b, 0f0b796f et 6233ee29. Le pilote DSY4 natif utilise 65 536 octets de tas et rend aussi le son sur les deux Celeste. desync confirme l’identité avec et sans profil sur 600, 600, 30 000 et 600 trames. Le masque 18 est maintenu par le script 0:18:30000. Les scénarios variés utilisent INPUT de P01, plus long que le script de P03h.

| Scénario | Fonctions visitées / émises | Sites | Passages | Chemins classés (passages) | Entrées f4 | Passages f4 |
|---|---:|---:|---:|---:|---:|---:|
| mixed varié | 6 / 6 | 87 | 35 480 | 12 603 | 600 | 16 230 |
| Celeste varié | 59 / 97 | 3 952 | 3 210 396 | 1 734 976 | 42 049 | 827 460 |
| Celeste maintenu | 61 / 97 | 3 952 | 210 433 673 | 108 990 872 | 3 291 976 | 64 900 236 |
| Practice Mod varié | 67 / 115 | 4 640 | 3 392 474 | 1 811 474 | 48 484 | 951 876 |

| Scénario | Recherches | Collisions | Allocations | Octets cumulés | GC périodique / pression |
|---|---:|---:|---:|---:|---:|
| mixed varié | 8 387 | 6 552 | 216 | 25 472 | 60 / 0 |
| Celeste varié | 869 694 | 897 810 | 45 085 | 1 012 948 | 60 / 2 |
| Celeste maintenu | 47 745 070 | 47 530 514 | 3 344 094 | 75 004 518 | 3 000 / 553 |
| Practice Mod varié | 927 439 | 923 338 | 61 073 | 1 306 179 | 60 / 4 |

Le bilan profile.json détaille aussi les appels et familles de chemins. Les sommes par site et hors site concordent avec les compteurs globaux. Lors de cet essai, la fonction report a été exécutée séparément après capture. Une tentative avant la fin de mixed a correctement refusé le corpus incomplet.

Dans mixed, le Proto 4 (lignes 13 à 17) est lié par C4 à G2, _update60. Dans les deux Celeste, f1 est lié par C1 à G0, all. À son PC 17 il crée f4 avec trois captures. Les lignes 19 à 27 du Proto 4 correspondent à la fermeture de parcours des tables dans la préface de femto8 (src/data/lua_api.h). Les 30,8 % de passages de f4 sur le scénario maintenu ne mesurent pas une durée. Aucune spécialisation ni validation console. Pause avant le bilan ARM.

<a id="p03j"></a>
## 2026-12-28 — P03j — Référence des présentations explicites

Depuis deepeel, hôte Linux, révisions et modifications locales P03i conservées. Diff supplémentaire dans tools/pico8/capture.c, tools/pico8_capture.py et tests/pico8_desync.py. Aucun changement dans les deux dépôts voisins.

```bash
for d in . ../m0boy ../femto8; do git -C "$d" rev-parse --short HEAD; git -C "$d" status --short; done
rg 'flip|cocreate|coresume|yield|metatable|cartdata|dget|dset' ../m0boy/{targets/pico8/runtime,recompiler/src/system/pico8}
python3 -B tests/pico8_desync.py
```

Révisions 61dbed64, 4f1eb541 et f9e5097. p8_natives.def associe flip à n_nop. p8c écarte les fonctions de coroutine de la préface. Aucune primitive native trouvée pour les métatables et cartdata/dget/dset.

Premier essai interrompu à la compilation par un #endif en trop, corrigé. Le pilote de référence intercepte p8_flip à la liaison GNU dès le chargement Lua et clôt DSY4 au nombre demandé. Le test impose aussi un délai de 30 secondes par capture. desync confirme 600 trames identiques entre deux scripts femto8, boucle infinie avec flip et callback _draw, pixel mobile et bouton 4 aux trames d’entrée 30 à 39 (base zéro). Domaines input, screen, palette, rng et fps. Contrôles P02 existants réussis.

Ce test valide le découpage du pilote sans fenêtre. Il remplace la présentation SDL, sans attente réelle, pause ni vidage cartdata. Il ne valide ni une console ni la suspension du C natif. Pause avant cette dernière.

<a id="p03k"></a>
## 2026-12-28 — P03k — Reprise native après flip

Depuis deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`, changements locaux précédents conservés. Diff supplémentaire dans tests/pico8_desync.py et, côté m0boy, p8c.c, p8_natives.def, p8main.c et docs/PICO8.fr.md. La première écriture dans le dépôt voisin a rencontré un montage en lecture seule, puis a réussi avec autorisation.

```bash
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
git -C ../m0boy diff --check
git diff --check -- tests/pico8_desync.py
```

Pour les programmes lisant flip, p8c émet une reprise aux CALL, TAILCALL et TFORCALL. Le retour interne −1 suspend la chaîne. Chaque cadre conserve son instruction et son sommet variable par indice de base. La pile Val reste accessible au GC et entre dans la sauvegarde avec les points de reprise. Le pilote conserve la phase et livre la première image produite pendant p8_start sans réexécuter la boucle. Format des états modifié. Les compteurs d’appels C incluent les appels de reconstruction.

Sous Linux, desync confirme 600 trames identiques sur input, screen, palette, rng et fps entre la boucle femto8 P03j et la variante native avec fermeture, appel terminal et table locale utilisée après flip, en normal et P8_GC_STRESS. Même résultat pour un second scénario avec flip dans _init, _update et _draw en normal, comparé au même script femto8. Chaque capture native concorde sur tous ses domaines avec sa reprise à 301. Tests P02 verts. TFORCALL suspendu non exercé spécifiquement.

Premier CTest arrêté sur ~/.platformio/platforms.lock en lecture seule. Relance autorisée réussie, 1/1 en 11,17 s. La construction de référence concerne la fixture habituelle, sans preuve du budget ARM avec flip. Aucune mesure physique. Pause avant P03l.

<a id="p03l1"></a>
## 2026-12-28 — P03l — Référence femto8 des coroutines

Depuis deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Changements locaux antérieurs conservés. Ajout du scénario dans tests/pico8_desync.py, sans modification des dépôts voisins.

```bash
python3 -B tests/pico8_desync.py
git diff --check -- tests/pico8_desync.py
```

Sous Linux, les deux commandes réussissent. Sur le domaine screen, deepeel desync confirme 600 trames identiques à un témoin femto8 sans coroutine. Chaque cycle affiche les couleurs 2, 3 et 4 pour la création (suspended), le premier coresume arrêté par yield (suspended) et le retour final (dead). Une condition fausse affiche 0. La locale calculée depuis le premier argument survit à la suspension. Le second coresume restitue le succès et deux résultats. Comme prévu par src/data/lua_api.h, yield(9) ne transmet pas 9 et le code repris ne reçoit pas 8 via yield. Le test vérifie nil à ces positions sans compter les résultats.

P02 et P03k restent verts. Ces 200 cycles établissent la référence femto8 uniquement. Pause avant le portage natif des coroutines.

<a id="p03l2"></a>
## 2026-12-28 — P03l — Cycle natif des coroutines

Depuis deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`, changements locaux précédents conservés. Diff local dans tests/pico8_desync.py et tools/pico8/logic.h. Dans m0boy, p8c.c, p8_natives.def, p8main.c, p8rt.c, p8rt.h, p8lib.c et docs/PICO8.fr.md. Régénérer les projets.

```bash
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
git -C ../m0boy diff --check
git diff --check -- tests/pico8_desync.py tools/pico8/logic.h
```

Le type thread utilise une table interne tracée par le GC. À la suspension, chaque emplacement sauvegardé occupe trois Val (registre, PC de reprise, sommet variable). La reprise reconstruit les appels au-dessus du cadre appelant. La capture logic suit la table interne en conservant le type de la valeur.

Sur hôte Linux, desync confirme 600 trames identiques à femto8 pour input, screen, palette, rng et fps en normal et sous P8_GC_STRESS. Dans chaque mode, sauvegarder après 302 trames, avancer une trame puis restaurer dans le même processus donne une capture identique sur tous les domaines natifs. P02 et P03k verts. CTest d’abord bloqué par le verrou PlatformIO en lecture seule, puis réussi avec autorisation (1/1 en 13,99 s). Contrôles de diff réussis.

La fixture de bout en bout ne valide pas les coroutines sur ARM. Aucun essai physique. Les erreurs, la reprise après la fin, les reprises imbriquées, flip dans la coroutine et yield avec captures locales ouvertes restent à traiter. Pause avant la référence des erreurs.

<a id="p03l3"></a>
## 2026-12-28 — P03l — Reprise après terminaison dans femto8

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Changements locaux antérieurs conservés. Scénario ajouté dans tests/pico8_desync.py, dépôts voisins inchangés durant cette étape.

```bash
python3 -B tests/pico8_desync.py
git diff --check -- tests/pico8_desync.py
```

Sous Linux, les deux commandes réussissent. Sur screen, deepeel desync confirme 600 trames identiques au témoin de couleurs 2, 3 et 4. Les 200 cycles vérifient la création en état suspended, le retour réussi de 7 en état dead, puis une nouvelle tentative de coresume qui renvoie false et « cannot resume dead coroutine ». L’état reste dead. Chaque échec de condition afficherait 0.

P02, P03k et le cycle natif P03l2 restent verts. Ce nouveau cas est validé uniquement dans femto8. Pause avant la comparaison native.

<a id="p03l4"></a>
## 2026-12-28 — P03l — Reprise native après terminaison

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Changements locaux antérieurs conservés. Dans m0boy, targets/pico8/runtime/p8main.c renvoie désormais false et « cannot resume dead coroutine » au lieu d’arrêter la cartouche. Documentation docs/PICO8.fr.md actualisée. Régénérer les projets. Dans deepeel, tests/pico8_desync.py applique les mêmes contrôles aux deux scénarios de coroutine.

```bash
git diff --check -- tests/pico8_desync.py
git -C ../m0boy diff --check
python3 -B tests/pico8_desync.py
```

Trois commandes réussies sur hôte Linux. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps. Après 302 trames, la coroutine terminée est sauvegardée avant la tentative de reprise. Après restauration, les 600 trames restent identiques au témoin natif sur tous les domaines capturés. P02, P03k et P03l2 restent verts.

Les erreurs du corps de la coroutine restent fatales. Aucun essai ARM ou physique. Pause avant la référence des reprises imbriquées.

<a id="p03l5"></a>
## 2026-12-28 — P03l — Référence femto8 des reprises imbriquées

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Scénario ajouté dans tests/pico8_desync.py. Changements locaux antérieurs conservés, aucune modification des dépôts voisins durant cette étape.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans coroutine (200 cycles de couleurs 2, 3 et 4). Les deux fils démarrent suspendus. Avant et après son yield, l’enfant se voit running et voit le parent normal. Le parent redevient running à chaque retour de coresume. Il cède à son tour après la première reprise, laissant les deux fils suspendus. À la seconde, il renvoie dans l’ordre inverse les deux résultats calculés par l’enfant depuis l’argument initial. Les deux fils finissent dead.

P02, P03k, P03l2 et P03l4 restent verts. Seule la référence femto8 couvre cette imbrication. Pause avant le portage natif.

<a id="p03l6"></a>
## 2026-12-28 — P03l — Reprises imbriquées natives

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Changements locaux antérieurs conservés. Dans m0boy, targets/pico8/runtime/p8main.c relie les appels actifs sur la pile C. Chaque appel conserve son indicateur de retour de yield. costatus distingue le fil courant (running) de ses parents actifs (normal). Documentation docs/PICO8.fr.md mise à jour. Régénérer les projets.

```bash
git diff --check -- tests/pico8_desync.py
git -C ../m0boy diff --check
python3 -B tests/pico8_desync.py
```

Trois commandes réussies sur hôte Linux. Le scénario nested_resume de tests/pico8_desync.py passe en natif en normal et sous P8_GC_STRESS. Dans chaque mode, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps. La restauration après 302 trames, avec les deux fils suspendus, donne une capture identique au témoin natif sur tous les domaines. P02, P03k et les scénarios précédents de P03l restent verts.

Le garde-fou contre la reprise d’un fil déjà actif renvoie false et un message dont la conformité reste à vérifier. Aucune mesure de profondeur maximale, aucun essai ARM ou physique. Pause avant la référence des reprises refusées.

<a id="p03l7"></a>
## 2026-12-28 — P03l — Référence femto8 des reprises refusées

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Scénario active_resume ajouté dans tests/pico8_desync.py. Changements locaux antérieurs conservés, dépôts voisins inchangés durant cette étape.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans coroutine (200 cycles de couleurs 2, 3 et 4). Quand le parent tente de se reprendre, il reste running et l’enfant reste suspended. Après un yield du parent et sa reprise, l’enfant tente de reprendre le parent. L’enfant reste running et le parent normal. Dans les deux cas, coresume renvoie false et « cannot resume non-suspended coroutine ». Les deux fils terminent normalement.

P02, P03k et les scénarios natifs précédents de P03l restent verts. Ces deux refus sont vérifiés dans femto8 uniquement. Pause avant la comparaison native.

<a id="p03l8"></a>
## 2026-12-28 — P03l — Reprises refusées en natif

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Ajout de active_resume à la boucle de tests natifs dans tests/pico8_desync.py. Changements locaux antérieurs conservés. Le moteur existant passe sans modification.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps. Sur les 200 cycles, les tentatives de reprendre le fil courant puis son parent actif renvoient false et « cannot resume non-suspended coroutine » sans modifier leurs états. Dans chaque mode, la restauration après 302 trames entre les deux refus reproduit le témoin natif sur tous les domaines capturés.

P02, P03k et les autres scénarios de P03l restent verts. Aucun essai ARM ou physique. Pause avant la référence des erreurs dans le corps d’une coroutine.

<a id="p03l9"></a>
## 2026-12-28 — P03l — Référence femto8 d’une erreur après yield

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Scénario error_resume ajouté dans tests/pico8_desync.py. Changements locaux antérieurs conservés, dépôts voisins inchangés durant cette étape.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans coroutine (200 cycles de couleurs 2, 3 et 4). Après le premier yield, le fil suspendu exécute `error("after yield",0)` à sa reprise. Le niveau zéro évite le préfixe de localisation. coresume renvoie false et « after yield ». Le fil passe à dead sans exécuter l’affectation suivante. Le programme principal poursuit les cycles.

P02, P03k et les scénarios natifs précédents de P03l restent verts. Cette référence couvre uniquement une erreur explicite de niveau zéro dans femto8. La primitive error est absente de p8_natives.def. Pause avant le portage natif.

<a id="p03l10"></a>
## 2026-12-28 — P03l — Erreur native après yield

Depuis la racine de deepeel `61dbed64`, m0boy `4f1eb541`, femto8 `f9e5097`. Changements antérieurs conservés. Diff local m0boy dans p8_natives.def, p8main.c et docs/PICO8.fr.md. La primitive error au niveau zéro utilise la remontée de suspension du C généré. coresume ferme les captures du fil en erreur et libère son emplacement de pile sans créer de nouvelle sauvegarde de suspension. Ajout de error_resume aux comparaisons natives dans deepeel.

```bash
git diff --check -- tests/pico8_desync.py
git -C ../m0boy diff --check -- targets/pico8/runtime/p8main.c targets/pico8/runtime/p8_natives.def docs/PICO8.fr.md
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
```

Contrôles réussis sur hôte Linux. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps. Sur les 200 cycles, coresume renvoie false et « after yield », le fil est dead et l’affectation suivante reste inexécutée. Après restauration à 302 trames, tous les domaines capturés concordent avec le témoin natif dans chaque mode. P02, P03k et les autres scénarios P03l restent verts.

Seul le niveau zéro explicite dans une coroutine est pris en charge. Les erreurs du moteur restent fatales. Aucun essai ARM ou physique. Pause avant la référence femto8 de flip dans une coroutine.

<a id="p03l11"></a>
## 2026-12-28 — P03l — Référence femto8 de flip dans une coroutine

Depuis la racine de deepeel `61dbed64`, m0boy `ac6702ff`, femto8 `f9e5097`. Ajout de flip_resume dans tests/pico8_desync.py. Changements locaux antérieurs conservés. Aucun changement apporté aux dépôts voisins à cette étape.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans coroutine. Chacun des 200 cycles occupe deux appels à _draw et trois images. La création du fil suspendu affiche la couleur 2. Pendant le seul appel à coresume, flip présente la couleur 3. Le fil se voit ensuite running et renvoie son argument augmenté de un. Le parent vérifie le succès, la valeur et l’état dead avant d’afficher la couleur 4.

P02, P03k et les scénarios natifs précédents de P03l restent verts. Ce nouveau cas couvre uniquement femto8. Pause avant le portage natif et la restauration au flip interne.

<a id="p03l12"></a>
## 2026-12-28 — P03l — Flip natif dans une coroutine

Depuis la racine de deepeel `61dbed64`, m0boy `ac6702ff`, femto8 `f9e5097`. Changements antérieurs conservés. Diff local m0boy dans targets/pico8/runtime/p8main.c et docs/PICO8.fr.md. Le flip remonte jusqu’au pilote en conservant la pile Val. À la trame suivante, coresume retrouve les registres en place sans réinitialiser le fil. L’instantané de yield est détaché après sa copie sur la pile. Ajout de flip_resume à la boucle native de tests/pico8_desync.py.

```bash
git diff --check -- tests/pico8_desync.py
git -C ../m0boy diff --check -- targets/pico8/runtime/p8main.c docs/PICO8.fr.md
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
```

Quatre commandes réussies sur hôte Linux. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps. Les 200 cycles présentent chacun une image dans coresume avant le retour de la valeur et le passage à dead. Dans les deux modes, la restauration après 302 trames au flip interne reproduit le témoin natif sur tous les domaines capturés. P02, P03k et les autres scénarios P03l restent verts.

Ce scénario exerce un seul fil avec flip. Aucun essai ARM ou physique. Pause avant la référence femto8 des captures ouvertes pendant yield.

<a id="p03l13"></a>
## 2026-12-28 — P03l — Référence femto8 d’une variable capturée pendant yield

Depuis la racine de deepeel `61dbed64`, m0boy `ac6702ff`, femto8 `f9e5097`. Ajout du scénario open_upvalue dans tests/pico8_desync.py. Changements locaux antérieurs conservés, dépôts voisins inchangés durant cette étape.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans coroutine (200 cycles de couleurs 2, 3 et 4). Pour un cycle commençant à n = k, le fil initialise x à k, publie la fermeture bump puis se suspend. À la trame suivante, bump porte x à k + 7 pendant que le fil reste suspended. À la reprise, le fil ajoute 1 et renvoie k + 8. Une fois le fil dead, bump renvoie k + 15. Le partage est ainsi vérifié dans les deux sens.

P02, P03k et les scénarios natifs précédents de P03l restent verts. Ce nouveau cas couvre uniquement femto8. Pause avant le portage natif.

<a id="p03l14"></a>
## 2026-12-28 — P03l — Partage natif d’une variable pendant yield

Depuis la racine de deepeel `61dbed64`, m0boy `ac6702ff`, femto8 `f9e5097`. Changements antérieurs conservés. Diff local m0boy dans p8main.c, p8rt.c, p8rt.h et docs/PICO8.fr.md. À la suspension, chaque registre capturé du fil conserve une référence à sa cellule UpV dans l’instantané. Le GC suit cette référence. À la reprise, le moteur rétablit les valeurs courantes et rattache les cellules aux registres par ordre croissant d’adresse.

```bash
git diff --check -- tests/pico8_desync.py tools/pico8/logic.h
git -C ../m0boy diff --check -- targets/pico8/runtime/p8main.c targets/pico8/runtime/p8rt.{c,h} docs/PICO8.fr.md
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
```

Premier essai natif open_upvalue interrompu avant comparaison avec « PICO-8 capture: invalid value » (code 2). Dans tools/pico8/logic.h, le domaine logic associe désormais la référence interne P8_SAVED_UPVAL au même identifiant que la cellule de la fermeture. Le garde de compilation préserve les anciens projets sans ce type.

Après reconstruction, quatre commandes réussies sur hôte Linux. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps (200 cycles). Après 302 trames, la restauration dans le même processus entre la modification par bump et la reprise reproduit le témoin natif sur tous les domaines capturés. P02, P03k et les autres scénarios P03l restent verts.

Ce cas exerce une variable numérique partagée avec une fermeture. Aucun essai ARM ou physique. Pause avant P03m.

<a id="p03m1"></a>
## 2026-12-28 — P03m — Référence femto8 des métatables

Depuis la racine de deepeel `61dbed64`, m0boy `93a42d2c`, femto8 `f9e5097`. Ajout du scénario metatable dans tests/pico8_desync.py. Changements locaux antérieurs conservés. Aucun changement apporté aux dépôts voisins.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans métatable (200 cycles de couleurs 2, 3 et 4). La table neuve n’a pas de métatable. Après installation puis remplacement, getmetatable renvoie la métatable attendue, y compris à la trame suivante. Après retrait par nil, getmetatable renvoie nil et le champ x conserve sa valeur initiale. À chaque opération, setmetatable renvoie la table d’origine.

P02, P03k et P03l restent verts. Ce nouveau cas couvre uniquement femto8 avec deux métatables vides. Pause avant le portage natif.

<a id="p03m2"></a>
## 2026-12-28 — P03m — Installation, remplacement et retrait en natif

Depuis la racine de deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Changements antérieurs conservés. Diff local m0boy dans p8rt.c, p8rt.h, p8lib.c, p8_natives.def et docs/PICO8.fr.md. Le champ owner de l’en-tête K_TAB contient l’index de la métatable en unités du tas (0 pour absence, maximum 8191). Le GC suit ce lien sans agrandir Tab. Dans tools/pico8/logic.h, une clé nil réservée à la capture représente ce lien dans logic. Dans tests/pico8_desync.py, le scénario vérifie aussi le champ stamp d’une métatable retenue uniquement par keeper après une allocation supplémentaire.

```bash
git diff --check -- tests/pico8_desync.py tools/pico8/logic.h
git -C ../m0boy diff --check -- targets/pico8/runtime/p8rt.{c,h} targets/pico8/runtime/p8lib.c targets/pico8/runtime/p8_natives.def docs/PICO8.fr.md
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
```

Quatre commandes réussies sur hôte Linux. Le scénario enrichi concorde avec le témoin sans métatable sur screen. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps (200 cycles). Après 302 trames, entre remplacement et retrait, la restauration dans le même processus reproduit le témoin natif sur tous les domaines capturés. P02, P03k et P03l restent verts.

Validation limitée aux tables ordinaires sans métaméthodes ni protection par __metatable. Aucun essai ARM ou physique. Pause avant la référence femto8 de __index avec table de repli.

<a id="p03m3"></a>
## 2026-12-28 — P03m — Référence femto8 de `__index` à valeur table

Depuis la racine de deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Changements locaux antérieurs conservés. Ajout du scénario table_index dans tests/pico8_desync.py.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans métatable (200 cycles). Le champ local false masque la valeur numérique de repli (couleur 2). Sa suppression par nil expose cette valeur (3). Une mutation de la table de repli devient visible immédiatement et une clé absente des deux tables renvoie nil (4). Les contrôles existants restent verts.

Ce cas couvre un seul niveau de repli dans femto8. Pause avant le portage natif.

<a id="p03m4"></a>
## 2026-12-28 — P03m — Repli natif par table

Depuis deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Changements antérieurs conservés. Diff local m0boy dans targets/pico8/runtime/p8rt.c et docs/PICO8.fr.md. Les deux chemins de lecture suivent les replis sans récursion, avec lecture brute de `__index` et limite de 100 consultations comme dans src/lua/lvm.c de femto8. Ajout de la clé entière 1 au scénario table_index.

```bash
git diff --check -- tests/pico8_desync.py
git -C ../m0boy diff --check -- targets/pico8/runtime/p8rt.c docs/PICO8.fr.md
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
```

Quatre commandes réussies sur hôte Linux. Sur screen, le scénario femto8 enrichi reproduit le témoin sans métatable. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps. Après 302 trames, la restauration reproduit chaque exécution native sur tous les domaines capturés. Suite verte.

Un seul niveau vérifié. Ni chaînes longues, ni cycles, ni fonctions de repli testés. Aucun essai ARM ou physique. Pause avant la référence des chaînes et cycles.

<a id="p03m5"></a>
## 2026-12-28 — P03m — Référence femto8 des chaînes et cycles de `__index`

Depuis deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Changements antérieurs conservés. Ajout du scénario index_chain dans tests/pico8_desync.py.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux essais négatifs sur hôte Linux. Sur screen, deepeel desync signale 8192 octets différents à la trame 1 (22 contre 00 en hexadécimal). Le yield de src/data/lua_api.h ignore ses arguments. La coroutine écrit donc le résultat dans observed avant chaque suspension. Au deuxième essai, même étendue à la trame 3 (44 contre 00). Dans src/p8_lua.c, sub ramène un début négatif à 1. Le test extrait les 16 derniers caractères avec `sub(v,#v-15)` pour ignorer la localisation de l’erreur.

Troisième essai réussi, suite verte. Sur screen, 600 trames identiques au témoin sans métatable (200 cycles). Le premier repli renvoie false, puis sa suppression révèle la valeur du deuxième repli. Après fermeture du cycle entre les deux tables, la lecture d’une clé absente fait échouer coresume avec le suffixe `loop in gettable` et la coroutine passe à dead. Pause avant la validation native de ce scénario.

<a id="p03m6"></a>
## 2026-12-28 — P03m — Chaînes et cycles de `__index` en natif

Depuis deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Changements antérieurs conservés. Ajout de index_chain à la boucle native de tests/pico8_desync.py. Diff local m0boy sur les fichiers contrôlés ci-dessous.

```bash
git diff --check -- tests/pico8_desync.py
git -C ../m0boy diff --check -- targets/pico8/runtime/p8rt.{c,h} targets/pico8/runtime/p8main.c recompiler/src/system/pico8/p8c.c docs/PICO8.fr.md
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
```

Premier essai interrompu avant comparaison native, producteur arrêté avec le code 2 et `frame 2: loop in gettable`. Après régénération, les lectures GETTABLE, GETTABUP hors globales et SELF propagent l’erreur à la coroutine active. Hors coroutine, elle reste fatale. Le message natif omet la localisation, seul le suffixe est vérifié.

Sur hôte Linux, suite verte. En normal et sous P8_GC_STRESS, deepeel desync confirme 600 trames identiques à femto8 sur input, screen, palette, rng et fps (200 cycles). Après 302 trames, avant la fermeture du cycle, la restauration reproduit chaque exécution native sur tous les domaines capturés. CTest d’abord bloqué en écriture dans le cache PlatformIO, puis réussi après autorisation (1/1). Aucun essai physique. Pause avant la référence des fonctions de repli.

<a id="p03m7"></a>
## 2026-12-28 — P03m — Référence femto8 de `__index` à valeur fonction

Depuis deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Changements antérieurs conservés. Ajout du scénario function_index dans tests/pico8_desync.py.

```bash
git diff --check -- tests/pico8_desync.py
python3 -B tests/pico8_desync.py
```

Deux commandes réussies sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans métatable (200 cycles). Le champ local false évite tout appel (couleur 2). Après suppression par nil, la fonction reçoit la table et la clé « x » et renvoie le numéro de trame interne n puis 99 (3). Pour la clé entière 7, elle reçoit la même table et renvoie false puis 99 (4). Chaque lecture manquante provoque un seul appel. Seul le premier résultat est visible, la seconde variable reste nil.

Suite verte. Cette référence couvre une fonction Lua sans suspension. Pause avant le portage natif.

<a id="p03m8"></a>
## 2026-12-28 — P03m — `__index` à valeur fonction en natif

Reprise de l'étape de Codex (quota épuisé). Depuis deepeel `61dbed64`, m0boy `df42e5fb`, femto8 `f9e5097`. Dans targets/pico8/runtime/p8rt.c, `table_get` appelle la fonction au-dessus du cadre courant avec la table et la clé, et garde un résultat. Le scénario function_index rejoint la boucle native de tests/pico8_desync.py (la cartouche y est désormais mémorisée).

```bash
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
```

Suite verte sur hôte Linux : 600 trames identiques à femto8 sur input, screen, palette, rng et fps en normal et sous P8_GC_STRESS, restauration reproduite. CTest 1/1. Non vérifié : suspension dans la fonction (non prise en charge, non détectée), récursion profonde par `__index`, ARM et matériel.

<a id="p03m9"></a>
## 2026-12-28 — P03m — Référence femto8 de `__newindex`

Depuis des worktrees sur deepeel `755eb0b2` (plus l’intégration de l’audit) et m0boy `7e3e3fb1`, femto8 `f9e5097`. Ajout des scénarios newindex et newindex_chain dans tests/pico8_desync.py. La commande prend désormais les chemins du générateur et de deepeel quand ils sont hors de l’arbre.

```bash
python3 -B tests/pico8_desync.py --generator BUILD/bin/m0recomp --deepeel DEEPEEL --lib LIBDSY4 --femto ../femto8
```

Suite réussie sur hôte Linux. Sur screen, deepeel desync confirme 600 trames identiques au témoin sans métatable pour les deux scénarios. Une clé présente (champ false ou élément du tableau) est écrite sans métaméthode. Une clé absente, ou retirée par nil, passe à la table de repli sans être créée dans la table d’origine. La fonction reçoit la table, la clé et la valeur (nombre, false et nil), son résultat est ignoré. La chaîne à deux niveaux s’arrête à la première table qui possède la clé. Le cycle fait échouer coresume avec le suffixe `loop in settable`. Pause avant le portage natif.

<a id="p03m10"></a>
## 2026-12-28 — P03m — `__newindex` en natif

m0boy `7b9ffc22`. Dans p8rt.c, `table_set` suit `__newindex` sans récursion (100 consultations), une table sans métatable garde le chemin direct au prix d’une lecture d’en-tête. L’appel des métaméthodes est commun avec `__index` (`meta_call`). Dans p8c.c, les écritures d’une cartouche reprenable passent par `p8_tryset_p`, qui fait échouer la coroutine sur un cycle. Les autres gardent `p8_set_p`. Le profil des sites compte les deux comme écritures.

```bash
cmake --build BUILD --target m0recomp p8c
python3 -B tests/pico8_desync.py --generator BUILD/bin/m0recomp --deepeel DEEPEEL --lib LIBDSY4 --femto ../femto8
ctest --test-dir BUILD -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
```

Suite verte sur hôte Linux. Les scénarios newindex et newindex_chain concordent avec femto8 sur input, screen, palette, rng et fps, en normal et sous P8_GC_STRESS, et la restauration reproduit chaque exécution. CTest 1/1, firmwares Pokitto gcc (81 976 octets) et clang (93 024 octets) construits. Non vérifié : suspension dans la fonction, ARM exécuté et matériel.

<a id="p03m11"></a>
## 2026-12-28 — P03m — Référence femto8 de `yield`, `error` et `flip` dans les métaméthodes

Ajout des scénarios meta_yield, meta_error et meta_flip dans tests/pico8_desync.py. Suite réussie sur hôte Linux (600 trames chacun, identiques au témoin sur screen). femto8 suspend une coroutine dans une fonction `__index` ou `__newindex` et la reprend là, même si la métatable change entre-temps. `error(message, 0)` dans ces fonctions termine la coroutine et `coresume` renvoie le message. `flip()` y présente une image, sur le fil principal comme dans une coroutine.

Essai négatif natif avec les mêmes scénarios avant portage : meta_yield diffère dès la trame 1 (8 192 octets d’écran). Le runtime de P03m10 prend le retour `-1` d’une métaméthode pour un résultat. Pause avant le portage natif.


<a id="p03m12"></a>
## 2026-12-28 — P03m — Suspensions dans les métaméthodes, opérateurs et accès bruts

`yield`, `flip` et `error` dans une fonction `__index` ou `__newindex` : la fonction reste dans la pile, l'accès devient un point de reprise (`meta<pc>` dans p8c.c) qui la rappelle sans refaire la recherche. Ajout de `__add`, `__sub`, `__mul`, `__div`, `__mod`, `__pow`, `__unm`, `__eq`, `__lt`, `__le`, `__len`, `__concat`, `__call`, et de `rawget`, `rawset`, `rawlen`, `rawequal`. Une suspension dans un opérateur ou dans `__call` est une erreur.

```bash
cmake --build output/pico8/build --target m0recomp p8c
python3 -B tests/pico8_desync.py
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$'
```

Hôte Linux : suite verte, meta_yield, meta_error, meta_flip et operators sur 600 trames identiques à femto8, GC forcé et restauration compris. CTest 1/1. Non vérifié : ARM, matériel, `__le` déduit de `__lt`, `__call` d'arité élevée.

<a id="p03n"></a>
## 2026-12-28 — P03n — cartdata, dget, dset

Natifs dans p8lib.c : 64 nombres en virgule fixe, nom de 1 à 64 caractères (lettres, chiffres, _), une seule ouverture par exécution, contenu dans les états. Stockage par deux fonctions faibles de plateforme ; seul p8_host l'écrit sur disque (`--cartdata DIR`). Les consoles gardent les valeurs en RAM.

Référence : le [manuel PICO-8](https://www.lexaloffle.com/dl/docs/pico-8_manual.html) dit que cartdata renvoie true quand des données ont été chargées ; femto8 renvoie true à toute première ouverture. Le manuel est suivi, et ce retour n'est pas comparé à femto8.

`python3 -B tests/pico8_desync.py` vert (scénario cartdata, 600 trames), CTest 1/1. Relecture vérifiée à la main sur hôte : trois lancements de p8_host relisent et incrémentent la valeur. Non vérifié : stockage sur console, indices hors limites, partage avec peek et poke à 0x5E00.

<a id="p03p"></a>
## 2026-12-28 — P03 — Instructions hôte par image, femto8 contre natif

`python3 -B tools/pico8_vs_femto.py CART... --frames 600` : les deux programmes en `-O2`, même harnais, `perf record -e instructions:u`, écriture de la trace retirée, audio compté à part. Cartouches de `femto8/carts`, hôte Linux x86-64.

| Cartouche | femto8 | natif | rapport |
|---|---:|---:|---:|
| Celeste | 3719 k | 1019 k | 3,6 |
| Evening Train Ride | 2393 k | 440 k | 5,4 |
| Hello World | 1265 k | 410 k | 3,1 |
| Maze | 67 k | 31 k | 2,2 |
| Picad | 55 k | 27 k | 2,0 |
| time, sspr, sfxtest | 390 à 424 k | 34 à 41 k | 10 à 12 |
| zoomtest | 527 k | 106 k | 5,0 |
| stattest | 5790 k | 392 k | 14,8 |

Limites : l'égalité des écrans n'a pas été contrôlée pendant cette mesure (Celeste l'est par le test de bout en bout) ; les valeurs de femto8 comprennent son propre chemin graphique ; aucune mesure ARM.

Recensement pour P03o, échecs du natif ou du harnais sur ces cartouches : Desert Drift (mémoire épuisée à la trame 0), Hunting Grounds et sfxmusictest (appel d'une valeur nil), tests (PEEK non compilé), Super Oval (p8c refuse), soundlooptest et touchtest (initialisation Lua du harnais), Pentagram (assertion de femto8).

<a id="p03o1"></a>
## 2026-12-28 — P03o — mset, sset, fset

p8c met les données de cartouche en RAM (`P8_CART_WRITABLE`, environ 17 Kio) seulement quand la cartouche lit `mset`, `sset` ou `fset` ; les états les emportent. Scénario writes de tests/pico8_desync.py : 600 trames identiques à femto8, restauration comprise ; CTest 1/1. Hunting Grounds démarre (120 trames, écran non comparé). Non vérifié : `reload`, coût en RAM sur console (trop grand pour META), ESPboy.

<a id="p03q"></a>
## 2026-12-28 — P03 — mesure corrigée, Desert Drift et fillp

La mesure [P03p](#p03p) comptait du côté natif le relevé d'état du harnais et un ramasse-miettes forcé toutes les 10 trames : elle sous-estimait l'avance du natif. Ici, domaine screen seul, sans collecte forcée, tas natif de 2 Mio, écrans comparés par `deepeel desync`.

| Cartouche | femto8 | natif | rapport | écran sur 600 trames |
|---|---:|---:|---:|---|
| Celeste | 3768 k | 441 k | 8,6 | identique |
| Desert Drift | 6343 k | 3240 k | 2,0 | identique |
| Evening Train Ride | 2375 k | 420 k | 5,7 | identique |
| Hello World | 1267 k | 369 k | 3,4 | identique |
| Hunting Grounds | 93 k | 30 k | 3,1 | identique |
| Maze | 64 k | 22 k | 2,9 | identique |
| Picad | 52 k | 20 k | 2,6 | identique |
| time | 415 k | 33 k | 12,6 | identique |
| sspr | 385 k | 25 k | 15,3 | identique |
| zoomtest | 521 k | 94 k | 5,5 | identique |
| stattest | 5791 k | 383 k | 15,1 | 76 octets diffèrent dès la trame 1 (affichage de stat(), cause non vérifiée) |

Desert Drift manquait de mémoire : les en-têtes du tas limitaient à 64 Kio. Les hôtes 64 bits ont maintenant des champs de 24 bits et 2 Mio ; les cibles 32 bits sont inchangées. `fillp` (motif et transparence, formes seulement) est comparé à femto8 par le scénario fill. Le son n'est pas comparé ; aucune mesure ARM.

<a id="p03r"></a>
## 2026-12-29 — P03o — carte mémoire : peek, poke, memcpy, memset, reload

`peek`, `peek2`, `peek4`, `poke`, `poke2`, `poke4`, `memcpy`, `memset`, `reload` (données telles que construites) et les opérateurs `@ % $`. Carte : données de cartouche, RAM utilisateur, cartdata, état de dessin (palettes, clip, stylo, curseur, caméra, fillp), écran, RAM haute (hôtes 64 bits seulement). Les autres registres sont des octets sans effet ; les registres de remappage ne sont pas gérés. Compilé seulement pour les cartouches qui s'en servent. Scénario mem identique à femto8 sur 600 trames ; CTest 1/1. Non vérifié sur console.

<a id="p03s"></a>
## 2026-12-29 — P03o — split

`split(chaîne, séparateur ou taille, conversion)`, champs vides compris, ramasse-miettes compris. Scénario split identique à femto8 sur 600 trames. Écart voulu : femto8 lit un séparateur chaîne d'allure numérique ("0") comme une taille ; le manuel réserve la taille aux nombres, c'est lui qui est suivi et ce cas n'est pas comparé.

<a id="p04a"></a>
## 2026-12-29 — P04, premier pas — profil de Desert Drift, print et liste des trous

Profil (300 trames, instructions hôte) : print 24 %, sspr 10 %, alloc_imm_try 10 %, line 9 %, raw_get_str 11 %. print lit maintenant une rangée de glyphe en un mot et saute les glyphes hors clip ; l'allocateur ne parcourt plus la liste des trous quand aucun n'est assez grand. **3,30 → 2,73 M instructions par image (−17 %)**. Scénarios femto8 et CTest verts. Essai rejeté : servir les grosses demandes d'objets depuis la zone libre (4,11 M, les tampons parcourent alors le tas). Restent : alloc_imm_try (~11 %), raw_get_str (~14 %), sspr, line.

<a id="p12a"></a>
## 2026-12-29 — P12, premier pas — ellipses pleines et sqrt

Profils : Train Ride passait 18 % dans les rangées d'ellipses (pixel par pixel) et 9 % dans sqrt ; Celeste 16 % dans les sprites et 11 % dans les lectures de champs, le code Lua traduit restant une petite part. Les rangées passent par le remplissage de rectfill et sqrt démarre au premier bit utile. **Train Ride 419 k → 354 k instructions par image (−15 %)**, scénario spans (clip, caméra, sqrt) identique à femto8, CTest 1/1. Ces parts sont mesurées sur PC ; sur Cortex-M0+ elles peuvent différer.

<a id="p03t"></a>
## 2026-12-29 — P03o — _ENV comme valeur, noms calculés, objets pris pour environnement

p8c détecte une cartouche qui lit ou écrit `_ENV`, a une locale `_ENV` ou calcule un nom de globale. Ses globales vivent alors dans une table, `_ENV` devient une variable capturée ordinaire, et `_init`, `_update`, `_draw` sont relus avant chaque appel. Les autres cartouches gardent les variables C. Au passage, une locale `_ENV` vue par une fonction imbriquée n'est plus prise pour les globales. Scénario env identique à femto8 sur 600 trames, restauration comprise ; CTest 1/1. Le coût de ce mode n'est pas mesuré. `_G` n'est pas défini, comme dans femto8 (non vérifié sur le vrai PICO-8). Non vérifié : ce mode avec les coroutines, sur console.

<a id="p03u"></a>
## 2026-12-29 — P03o — run et reset

`reset` remet l'état de dessin. `run` sort du code en cours par `longjmp` et redémarre la cartouche ; le compteur de trames de l'hôte continue, cartdata peut être rouvert, les données de cartouche modifiées reprennent leur valeur d'origine. Le redémarrage (menu compris) remet maintenant les globales à zéro : elles pointaient encore dans l'ancien tas, que le ramasse-miettes pouvait suivre. Vérifié sur hôte seulement : une cartouche qui se relance trois fois donne l'écran attendu ; scénarios femto8 et CTest verts. run n'est pas comparé à femto8 (son harnais ne pose pas le point de retour). Non vérifié : run depuis une coroutine, paramètre de run, console.

<a id="p03v"></a>
## 2026-12-29 — P03o — stat

`stat` répond à la mémoire utilisée (0, chiffre propre à ce runtime), à l'usage processeur (1, 2 : 0, non mesuré), au presse-papiers et au paramètre (vides), à la cadence (7, 8), au nombre d'écrans (9) ; le reste vient de l'audio. Scénario stat identique à femto8 sur 600 trames pour les valeurs indépendantes de la machine. L'écart de stattest est donc attendu.

<a id="p03w"></a>
## 2026-12-29 — P03o — Super Oval, fin du recensement

Super Oval porte un octet nul au milieu d'une chaîne ; le lecteur de cartouche de femto8, repris par p8c, traite le source comme une chaîne C et le coupe là (`unfinished string`). Le corriger demande de changer le lecteur de femto8 ou d'écrire le nôtre : reporté à P14. Non vérifié en lançant femto8. Le langage recensé sur femto8/carts est sinon couvert ; restent load, cstore, tline, rrect.

<a id="p04b"></a>
## 2026-12-29 — P04 — essai rejeté : deux listes de trous

Séparer les trous d’un objet et les grands, pour que les grosses demandes ne parcourent plus les petits : Desert Drift passe de 2,73 à 3,01 M instructions par image (alloc_imm_try 11 % → 20 %). Annulé. Avant un autre essai, mesurer la taille des demandes et la longueur des parcours.

<a id="p04c"></a>
## 2026-12-29 — P04 — trous rangés par taille

Mesure sur Desert Drift (300 trames) : deux tailles demandées, 4 et 5 unités ; une demande de 4 sautait 100 trous en moyenne, une de 5 en sautait 900. Trois listes (miettes, un objet exactement, plus grand), un grand trou grignoté changeant de liste. **2,73 → 2,44 M instructions par image (−11 %)** ; alloc_imm_try sort du profil. Scénarios femto8 et test de bout en bout verts, firmwares Pokitto compris. Explique aussi l’échec [P04b](#p04b), dont le même défaut restait. Coût en RAM sur console : deux têtes de liste de plus, non mesuré.

<a id="p09a"></a>
## 2026-12-29 — P09, premier pas — raccourci de lecture de champ

p8_gets_p suit la chaîne de collisions en comparant le pointeur de la clé constante, avant le chemin général. **Celeste 416 → 368 k instructions par image (−11 %), Desert Drift 2,44 → 2,06 M (−16 %)**. Un essai limité à la première case ne gagnait que 2 %. Scénarios femto8 et test de bout en bout verts. Ce ne sont pas encore les champs à emplacement fixe de P09.

<a id="p12b"></a>
## 2026-12-29 — P12 — sspr et texte sous motif

**Bogue corrigé, introduit avec fillp ce jour** : sspr et print appliquaient le motif de remplissage, que femto8 réserve aux formes. sspr découpe maintenant le rectangle visible une fois. Scénario sspr (motif, clip, caméra, retournements, échelles) identique à femto8, test de bout en bout vert. Desert Drift : 1,86 M instructions par image.

<a id="p03x"></a>
## 2026-12-29 — P03 — Celeste sur META dans gm0

Firmware de Celeste : 163 492 octets de flash (66,5 %), 31 452 octets de RAM statique (96 % de 32 Ko). gm0 construit depuis m0boy/targets/m0plus/gm0 (gcc -O2), appuis rejoués (--play-input), images console 600 à 2400, niveau 1. **Estimation d’émulateur, pas une mesure sur console.** 793 k cycles par image à 60 Hz pour un budget de 800 k : l’horloge est entièrement comptée, dont environ 15 % d’attente (m0_micros). Postes : draw_screen 15 %, p8_gfx_sprite 10 %, p8_audio_render 6 %, m0_lcd_done_seq 6 %, memcpy 5 %, p8_gets_p 5 %. Les fonctions du runtime Lua visibles (gets_p, call, eq, tables, f4) font environ 12 %. Conclusion : pour ce jeu, le rendu passe avant la refonte du générateur (P05–P09). La cadence du jeu à 30 images/s n’a pas été comptée directement.

<a id="p12c"></a>
## 2026-12-29 — P12 — sprites par mots

p8_gfx_sprite n’a plus qu’un chemin : chaque rangée de 8 pixels devient un mot de couleurs et un mot de masque (transparence, découpe), écrits en deux accès 32 bits au plus, quel que soit l’alignement. La table d’opacité disparaît. Scénario spr (tous alignements, bords du clip, retournements, palette, palt, caméra) identique à femto8, test de bout en bout vert. PC, Celeste : 370 → 365 k instructions par image, sans effet notable. gm0 META, mêmes appuis, 2400 images : p8_gfx_sprite 175 → 127 M cycles (−28 %), estimation d’émulateur.

<a id="p05a"></a>
## 2026-12-29 — P05, filet préalable — programmes Lua aléatoires

Nouveau tests/pico8_random.py : 18 fonctions par graine (arithmétique 16.16, bits, comparaisons, tables, boucles, fermetures, varargs, chaînes), affichées à l’écran et comparées à femto8 par desync. Commande : `python3 -B tests/pico8_random.py --seed 100 --count 30` (--keep garde les cartouches en échec). Trouvé et corrigé dès les premières graines : **pile Lua de 72 valeurs sur toutes les cibles** (4096 sur hôte, PC et AKA ; META et Pokitto restent à 72), **tostr ignorait ses drapeaux** hexadécimal et entier, printh ne faisait rien en natif. Graines 1–4 et 100–129 identiques.

Manque consigné, non corrigé : le préprocesseur de femto8, que m0recomp réutilise, refuse `~((b))` et `~(b)^^c` ; le générateur écrit bnot().

<a id="p08a"></a>
## 2026-12-29 — P08, premier pas — registres connus comme nombres

p8c calcule par point fixe, pour chaque instruction, les registres qui sont des nombres sur tous les chemins (jamais ceux qu’une fermeture capture) ; + - * / % & | ^^ == < <= émettent alors le calcul direct. P8C_GENERIC=1 garde l’émission générique. tests/pico8_random.py fait changer des variables de type ; graines 1–30 identiques à femto8, et avec l’analyse sabotée (captures ignorées) 11 sur 12 diffèrent, donc le test la voit.

**Gain faible.** 66 opérations spécialisées sur Celeste, 74 sur Desert Drift. PC : Celeste 369 → 361 k instructions par image (−2 %), Desert Drift inchangé. META dans gm0 : flash −272 octets, code généré 88,1 → 87,5 M cycles sur 1904. Les valeurs des jeux viennent surtout de champs et de globales, de type inconnu. Pas encore de représentation intermédiaire séparée (P05) : l’analyse lit le bytecode.

<a id="p03y"></a>
## 2026-12-29 — P03 — cadence de Celeste sur META, correction de P03x

**P03x comptait un budget faux** : « 800 k cycles par image à 48 MHz ». Le firmware démarre à **70 MHz** (meta_clock, SysTick à 70 000 cycles par ms, lu dans une copie instrumentée de gm0), et une « image » gm0 (--frames) vaut 800 k cycles, pas 1/60 s à cette fréquence. Compté dans la RAM du firmware : 207 images de jeu en 6,86 s d’horloge firmware, **30 images/s**, titre comme niveau 1. Budget : 2,33 M cycles par image de jeu. Estimation d’émulateur.

draw_screen, instruction par instruction : conversion environ 140 M cycles sur 2400 tranches, attente de la fin du transfert SPI environ 250 M (boucle et m0_lcd_done_seq). Le transfert de l’écran limite ; accélérer la seule conversion n’ajouterait que de l’attente. Aucun gain de vitesse nécessaire pour ce jeu ; restent la RAM (96 %) et la pile de 72 valeurs.

<a id="p03z"></a>
## 2026-12-29 — P03 — pile Lua et tas des cartouches d’essai

Hôte avec P8_STACK_STATS et P8_STATS=1, 900 trames par bouton tenu (O, X, droite+X), cartouches de femto8/carts compilées (Super Oval ne se compile pas). Pile Lua la plus profonde : Celeste 54 valeurs, Desert Drift 38, sfxmusictest 24, les autres 18 ou moins ; **la limite de 72 des consoles n’est atteinte par aucune**, on ne la change pas. Parties courtes sans vraie séquence de jeu : ce relevé ne prouve pas qu’aucune ne la dépasse plus loin, et un dépassement s’arrête sur « stack overflow ». Données vivantes (hôte 64 bits, tas de 2 Mio) : Celeste 22 808 octets, et elle tourne sur META ; Desert Drift 653 408 octets, hors de portée des 18 432 octets du tas META.

<a id="p03m"></a>
## 2026-12-30 — P03 — Celeste sur une vraie META

Firmware `--target meta` de `celeste.p8.png` (m0boy `18a3e026`) : 163 056 octets de flash (66,3 %), 31 436 octets
de RAM statique (95,9 %), flashé et lancé. Mesure sur la console, `p8_frames` lu par `meta-usb.py` sur deux fenêtres
de 20 s : **30,0 images/s** à l'écran titre puis en jeu, la cadence native de la cartouche. `p8_screen` relu montre
le premier niveau avec le personnage. Aucune faute enregistrée. Non vérifié : son, ressenti des commandes, niveaux
suivants (pile Lua de 72 valeurs, tas).


<a id="p14a"></a>
## 2026-12-30 — P14, premier lot — rrect, rrectfill, tline

m0boy 240f30b7. Commande : `python3 -B tests/pico8_api.py --generator M0RECOMP` (runtime natif contre femto8, DSY4,
domaine `screen`). Résultat : identique sur 600 trames ; contrôle négatif (rrectfill de femto8 non ajusté) :
écart dès la trame 1. Le test demande w-1 et h-1 à femto8 pour `rrectfill`, qui y remplit un pixel de plus que
`rrect` avec les mêmes arguments ; non vérifié sur un PICO-8 officiel. CTest `pico8_native_end_to_end` vert.
Restent : `load`, `cstore`, l'octet nul du source (Super Oval), et le reste de P14.

<a id="p14b"></a>
## 2026-12-30 — P14 — octet nul dans le source (Super Oval)

m0boy `72b81c88`. La cartouche `Super Oval.p8` (femto8/carts) contient un octet nul brut dans une chaîne ; le lecteur rend
une chaîne C, le source était coupé là (`unfinished string`). p8c lit désormais une copie temporaire où chaque octet
nul d'un `.p8` devient `\000`. Super Oval se compile et tourne 600 trames (`screen_hash=af04bd13`, hôte). CTest
`pico8_native_end_to_end` vert, avec une cartouche synthétique à octet nul. Non comparé à femto8, qui coupe le même
source ; `.p8.png` et une cartouche cumulant octet nul et `#include` ne sont pas traités.

<a id="p14c"></a>
## 2026-12-30 — P14 — load et cstore : non écrits

Dans les cartouches de femto8/carts, `cstore` n'apparaît que dans deux outils qui exportent vers un autre fichier
(`Picad.p8`, `soundlooptest.p8`) et `load` dans aucun jeu (`tests.p8` les met en commentaire). Les écrire demanderait
une compilation de plusieurs cartouches ensemble et une copie modifiable de la cartouche en RAM (17 Kio). Reportés
tant qu'aucun jeu ne les demande ; un appel arrête le jeu avec son nom.

<a id="p04d"></a>
## 2026-12-30 — P04 — les tampons cherchent leur trou dans les listes

m0boy `6c8c5ec8`, hôte Linux. Depuis `730e5500`, les trous sont rangés en trois listes par taille, mais `alloc_buf_try` balayait encore toute la région des objets puis reparcourait les listes pour retirer le bloc. Il parcourt maintenant les seules listes utiles, avec le même choix (plus petit bloc suffisant, adresse la plus basse).

Choix comparé à l’ancien balayage par une assertion temporaire sur une cartouche synthétique qui fragmente le tas (tables de tailles variées créées et abandonnées, tas de 70 000 à 120 000 octets), environ 20 000 appels : aucun écart. Celeste, Desert Drift et Train Ride prennent ce chemin moins de dix fois sur 600 trames.

| Tas | instructions avant | après | collectes | écran |
|---:|---:|---:|---:|---|
| 80 000 | 757,9 M | 733,6 M (−3,2 %) | 1790 | identique |
| 90 000 | 609,7 M | 592,2 M (−2,9 %) | 1104 | identique |

2000 trames. Sans pression mémoire, le chemin n’est pas pris et le gain est nul. CTest `pico8_native_end_to_end` réussi (images de référence, GC forcé, états). Aucune mesure ARM.

<a id="p14d"></a>
## 2026-12-30 — P14 — avis MIT de femto8 dans les projets générés

Les fonctions Lua de l’API de femto8 sont compilées dans chaque projet ; le générateur écrit désormais `LICENSE-femto8.txt` à côté, sur toutes les cibles. CTest `pico8_native_end_to_end` réussi (présence contrôlée sur le projet META).

<a id="p14e"></a>
## 2026-12-30 — P14 — progression du son comparée à femto8

Les synthétiseurs sont indépendants, donc les échantillons ne sont pas comparés. Le scénario audiostat de `tests/pico8_desync.py` affiche `stat(46..49)`, `stat(54)` et `stat(57)` et les compare à femto8. Il a trouvé **`stat(57)` rendu comme le nombre 0, vrai en Lua** : c’est maintenant un booléen.

Il a aussi conduit à la durée des notes : PICO-8 compte `speed × 183` échantillons à 22 050 Hz par note ([wiki](https://pico-8.fandom.com/wiki/Memory)), le natif comptait `(speed + 1) / 128` s, comme femto8. Les deux coïncident à la vitesse 16 ; à la vitesse 4 le natif était 18 % trop lent, à la vitesse 1 1,9 fois trop lent. Corrigé ; pas de mesure sur un vrai PICO-8, pas d’écoute.

Limites du scénario, toutes du côté de la comparaison : femto8 n’applique une commande qu’au rendu audio suivant (les trames de commande sont masquées) ; son `stat(50..53)` rend des échantillons et non un numéro de note ; les sfx sont à la vitesse 16 ; la musique est coupée à la trame 340, car femto8 reboucle vers la trame 380 au lieu de 392 (**non expliqué**). `stat(26)` et `stat(56)` (ticks de musique) restent à 0 en natif.

Commande : `python3 -B tests/pico8_desync.py --generator …/m0recomp --deepeel … --lib …/libdsy4.a --femto ../femto8` : tous les scénarios réussis. CTest `pico8_native_end_to_end` réussi.

<a id="p06m"></a>
## 2026-12-30 — P06 — mesure avant les appels directs

Celeste natif (`Celeste.p8.png`, hôte x86-64, `-O2`, 600 trames, `perf record -e instructions:u`) : environ 396 000
instructions par image hors son. En part de l'échantillon total (harnais de capture compris) : `p8_gfx_sprite` 19 %,
`p8_gets_p` 9 %, `p8_gfx_map` 3 %, rendu audio 3 % ; `p8_call` reste sous 2 %. **P06 n'est pas rentable sur ce jeu** :
reporté jusqu'à une cartouche où les appels pèsent. `p8_gets_p` est déjà un accès direct au hachage, clé comparée par
pointeur. Aucune mesure ARM.

## 2026-12-30 — P14 — ipairs, pack, stop, holdframe, extcmd

Sonde : une cartouche qui lit chaque nom de l’API, convertie avec `m0recomp` ; les avertissements « read but never defined » donnaient `ipairs`, `pack`, `stop`, `holdframe`, `extcmd` en plus de `load`, `cstore`, `serial`, `trace`, `cd`, `pcall`. Les cinq premiers sont ajoutés (m0boy 4537a2e5). Contrôles : `python3 -B tests/pico8_lib.py --generator …/m0recomp` réussi, `pack` relu sous `P8_GC_STRESS`, CTest `pico8_native_end_to_end` réussi. Non comparé à femto8 ni vérifié sur console.

## 2026-12-30 — P12 — découpe des lignes de sprite une seule fois

m0boy 758b4a72. Celeste, hôte desktop, 600 images, entrées du banc, `perf record -e instructions:u` (hors audio et écriture de la capture) : 394 512 → 376 178 instructions par image (−4,6 %). Une seule mesure de chaque. Contrôles : capture des écrans identique octet à octet ; cartouche synthétique à découpe, caméra, retournements et palette modifiée, empreintes identiques à 1, 37, 300 et 601 images ; CTest `pico8_native_end_to_end` réussi. Non mesuré sur console.


## 2026-12-31 — Celeste sur META : mémoire, son, TAS par USB

Console réelle. Trois défauts : « attempt to index a string value » après le niveau 1, craquements audio, puis `out of memory`.

Corrections dans m0boy : `str[i]` ; nœuds de hachage de 10 octets sur petit tas ; tas 17 408 octets et pile C de 2 352 octets
(elle n'en avait que 1 328 pour une chaîne d'appels directs de 1 352) ; anneau audio 1 024 × 8 bits (738 échantillons par
image à 30 i/s, pour 512 de file auparavant). Le message « index a string value » n'a jamais été reproduit sur PC : la
cause par débordement de pile reste une hypothèse.

Nouveau : relecture d'entrées par USB, une entrée par lecture de manette (`-DMETA_USB_PLAY=1`, `tools/meta-usb.py play`).
Les quatre premiers niveaux du TAS any% de [celesteclassic/tasdatabase](https://github.com/CelesteClassic/tasdatabase)
passent sur le runtime compilé avec un grand tas ; la première entrée d'un niveau suit l'image où
`player_spawn.state==2 and delay==0`. Les niveaux à ballons demandent en plus les graines du fichier.

Sur console, le TAS s'est rejoué puis a fortement ralenti avant `out of memory`, comme sur PC (image 443, niveau 4).
Mesures PC 32 bits sur ce passage, nœuds compacts, collecte à chaque image : pic vivant 17 788 octets ; échec à 20 480,
réussite à 21 504. Au pic : tables 3 040 (190 blocs), fermetures 2 584 (161), nœuds 10 556, tableaux 1 240. À l'échec,
il reste 1 mot entre les deux régions : la région immuable garde des trous de 16 octets trop morcelés pour les tampons.

Il manque environ 4 Ko au tas de 17 408 octets. Aucun réglage ne les donne : il faut réduire la représentation des
objets (références de 16 bits pour `Tab`, `Clo`, `UpV` ; nœuds de 8 octets ; clés partagées entre tables de même forme).

## 2026-12-31 — PICO-8 : compactage des objets entre deux images

Après un GC, si les trous de la région immuable dépassent 1/32 du tas, les objets d'une taille montent dans les trous
à la fin de l'image (aucun pointeur C vivant) ; les tables et fonctions utilisées comme clés ne bougent pas. Un bloc
libre d'une seule unité écrasait l'en-tête voisin dans le premier essai : jamais créé désormais. Mesures PC 32 bits,
TAS des niveaux 1 à 4 : tas 17 408, échec à l'image 452 (443 avant) ; 18 432, 456 ; 20 480, passe (échec à 456 avant),
`screen_hash=884b85bd`. Sous `P8_GC_STRESS` (compactage à chaque image) et `P8_HEAP_DEBUG`, même empreinte ;
`ctest -R pico8` : 1/1. Pas rejoué sur la console.

**Écart** : le pic vivant mesuré est de 17 792 octets, au-dessus des 17 408 de la META : le compactage seul ne suffit
pas. Leviers chiffrés au pic : fermetures de 12 octets au lieu de 16 (161 blocs, environ 640 octets), nœuds de 8 octets
au lieu de 10 (395 nœuds, environ 790 octets).

## 2026-12-31 — PICO-8 : méthodes en ROM et enregistrements

Deux changements génériques de `p8c` et `p8rt`, tirés de la seule analyse statique (désactivés par `P8C_GENERIC=1` ou
quand le programme manipule `_ENV`).

- **Méthodes en ROM.** Une suite `obj.nom = function … end` sur une table créée là, où chaque fonction ne capture que
  `obj` et où chaque nom n'est affecté nulle part ailleurs, ne crée plus ni fermetures ni champs : la lecture du champ
  rend une valeur qui contient la table et le numéro de la méthode, sans allocation.
- **Enregistrements.** Les clés constantes écrites sur une table créée par le programme sont en ROM ; la table ne garde
  que les valeurs (4 octets + 1 octet de type par champ en 32 bits). Toute autre clé va dans la partie hachée : une
  prévision fausse ne coûte que la place, la sémantique ne change pas.

Mesures PC 32 bits, TAS des niveaux 1 à 4, 700 images, `screen_hash=884b85bd` à chaque réussite :

| Étape | Pic vivant | Plus petit tas essayé qui passe |
|---|---|---|
| compactage seul | 17 792 o | 20 480 |
| méthodes en ROM | 13 136 o | 15 360 |
| enregistrements | 10 192 o | 11 264 |

Sous `P8_GC_STRESS` et `P8_HEAP_DEBUG` : même empreinte. `tests/pico8_lib.py` couvre les méthodes et les
enregistrements (`rawset`, clé calculée, `__index`, `__newindex`, `pairs`), avec et sans `P8C_GENERIC=1`.
Sur la META (tas de 17 408 octets), les 459 entrées du TAS sont rejouées par USB sans erreur et le jeu continue
à environ 30 images par seconde.

## 2026-12-31 — PICO-8 : Lua évincé des chemins chauds (vitesse sur la META)

Jeu entier rejoué par USB sur la META (3 010 entrées, aucune lecture hors file, salle finale (6,3) sans mort comme sur
PC). Tout est déduit de la cartouche par le recompilateur, rien n'est propre à Celeste.

- Envoi de l'écran en parallèle du dessin de l'image suivante.
- Accès direct aux champs par emplacement connu ; chemins courts pour l'égalité, les éléments de tableau.
- Parcours d'objets : les éléments rejetés par un test d'égalité sur un champ sont sautés en C.
- Suites « champs, additions, comparaison » compilées en C, avec repli sur le code normal si un type diffère.
- `abs`, `flr`, `max`, `min` en ligne quand la cartouche ne les redéfinit pas.
- `count` natif : la version Lua appelait `type()` et créait une chaîne à chaque test de collision
  (ramassages sur PC : 2029 → 1178).

| Étape | Durée du TAS | Salle 400 m | Salle 500 m |
|---|---|---|---|
| envoi parallèle | 112,8 s | 23 | 17 |
| accès directs et chemins courts | 102,3 s | 27 | 22 |
| parcours d'objets en C | 101,7 s | 27 | 23 |
| comparaisons en C | 101,2 s | 27 | 23 |
| `count` natif | 100,8 s | 29 | 27 |
| boucles de rejet compilées en C | 99,9 s | 30 | 30 |

(salles en images par seconde, cadence visée : 30). Flash : 217 356 octets sur 245 760.

Dernière étape : quand le corps d’une boucle sur une liste ne fait que lire, additionner et comparer avant de passer à
l’élément suivant, les éléments rejetés sont parcourus en C ; ce qui ne dépend pas de l’élément (`obj.x`, `hitbox`, `ox`)
n’est lu qu’une fois. Toutes les salles tournent à 30 images par seconde.
PC, tas de 17 408 octets : `frames=3300 peak_live=12404 screen_hash=99a97a61`, identique sous `P8_GC_STRESS` et
`P8_HEAP_DEBUG`. `ctest -R pico8` (m0boy) et `tests/pico8_lib.py` passent.

Pistes suivantes, plus nécessaires pour la cadence de Celeste : `mget`/`fget` en ligne ; `add`, `del`, `all`, `foreach` natifs.

## 2026-12-31 — PICO-8 — TAS entier contre femto8, options de compilation META

**Contre femto8**, TAS de Celeste entier (3 300 images, cartouche de test avec les phases de ballons imposées), instructions x86 par image hors son, `tools/pico8_vs_femto.py --input` : femto8 2 476 k, natif 351 k, **7,1×**, écrans identiques sur les 3 300 images. Mêmes conditions, 600 images de cinq cartouches : Celeste 9,7×, Train Ride 5,2×, Desert Drift 3,1×, Hello World 4,1×, Maze 6,3×. La lecture du script d’appuis (refaite à chaque image) et l’écriture de la trace étaient comptées dans le jeu : corrigé, les mesures précédentes sur film sous-estimaient le rapport.

**META, sans limiteur de cadence** (`P8_UNCAPPED` ajouté à la main dans le projet d’essai), même film :

| Variante | Temps | Images/s | Flash (240 Kio utiles) |
|---|---:|---:|---:|
| `-O2` | 72,8 s | 41,2 | 217 356 o |
| `-O2 -flto` | 71,8 s | 41,9 | 213 508 o |
| `-O3` sur `p8gfx.c`, `p8rt.c`, `p8lib.c` | 70,8 s | 42,4 | 240 596 o |
| `-O3`, avec ou sans LTO | ne tient pas | | +4,7 à +9,5 Kio |
| `-Os -flto` | écran noir, rejeu bloqué (cause non cherchée) | | 197 880 o |

`-O2` reste le réglage : les gains sont de 2 à 3 %. LTO se lie depuis le remplacement des sauts courts des fonctions assembleur, avec `-Wl,-u,meta_fault_c -Wl,-u,SysTick_body -Wl,-u,meta_usb_msc_run`. Pas de PGO : rien ne rapatrie les profils de la console.


## 2026-12-31 — P07 : `add`, `del` et `deli` natifs

`add`, `del` et `deli` étaient les fonctions Lua de l'API de référence, compilées avec la cartouche. Ce sont
maintenant des natifs de `p8lib.c`, qui lisent et écrivent dans le même ordre qu'une boucle Lua (métaméthodes et trous
identiques). `all` et `foreach` restent en Lua : ils rappellent du code de la cartouche, qui peut se suspendre.

- Cartouche d'essai (ajouts, insertions, suppressions, `nil`, métatable, parcours avec suppression) : sortie
  identique à femto8.
- Cartouche qui vit de ces trois fonctions, 600 images, hôte Linux : 210,9 M instructions → 99,7 M (2,1×), même écran.
- Film entier de Celeste : écran identique, gain de 0,1 % seulement (le jeu les appelle peu).
- Correctif au passage : un profil compte de nouveau tous les accès (chemins directs des champs) et les collectes des
  compactages ; `tests/pico8_sites.py` repasse.

## 2026-12-31 — P05 clos : deux émissions au choix

`m0recomp cart --meta-precise` produit la traduction générique (l'oracle), consignée dans `src/p8_config.h` ; le mode
spécialisé reste le défaut. Le code produit est identique à celui de `P8C_GENERIC=1`. L'analyse des blocs et des types
demandée par l'étape est déjà dans `p8c.c`, et le générateur de programmes à graine (`tests/pico8_random.py`, 60
cartouches identiques à femto8) la contrôle. Une représentation intermédiaire séparée n'est pas écrite : les
spécialisations actuelles n'en ont pas besoin.

## 2026-12-31 — PICO-8 : clôture du plan

| Étape | Issue |
|---|---|
| P05 | deux émissions au choix (`--meta-precise`) ; pas de représentation intermédiaire séparée |
| P07 | `add`, `del`, `deli` natifs ; `all` et `foreach` écartés : ils rappellent du Lua, peu appelés par Celeste |
| P09, P10 | champs à emplacement et enregistrements faits ; analyse d'échappement écartée, la cadence est tenue |
| P11 | LTO et `-O3` mesurés sur META, `-O2` gardé ; autres consoles non vérifiées |
| P13 | transfert de l'écran par DMA pendant l'image suivante, déjà en place |
| P15 | les deux modes validés ; le spécialisé reste le défaut |

Contrôles (hôte Linux) : `pico8_lib`, `pico8_api`, `pico8_desync`, `pico8_random` en modes spécialisé et précis ;
`pico8_roots`, `pico8_sites` ; film de Celeste, même écran final (`99a97a61`) dans les deux modes. Console : film entier,
3010 images, 100,2 s, 30 images par seconde dans toutes les salles (un premier passage avait donné 28 à 29 dans trois
salles, non reproduit). La fenêtre PC garde désormais `cartdata` dans `NOM.p8d` (essai : la valeur survit à trois
exécutions).

## 2027-01-01 — Plan de remplacement total de femto8

Décision du propriétaire : remplacer femto8 entièrement, du source Lua au C sans bytecode. Plan écrit dans
[PLAN-REMPLACEMENT-FEMTO8.fr.md](PLAN-REMPLACEMENT-FEMTO8.fr.md), aucune étape commencée. Relevé fait pour ce plan : la
table `font_map` de `p8_font.h` (8 192 octets) est identique à celle de `data/pico_font.h` de femto8, et `fix32.h` se
déclare porté de femto8, alors que l'avis `LICENSE-femto8.txt` ne mentionne que les fonctions Lua.

<a id="audit-f0"></a>
## 2027-01-01 — Audit avant F0, typage et coût du C

Depuis deepeel 0ffbf444, m0boy b2fb1cfe, femto8 f9e5097. Arbres deepeel et m0boy déjà modifiés, conflit préexistant dans src/explore/auto.c, plan de remplacement initial non suivi. Aucun changement de compilateur. [Audit](AUDIT-FEMTO8.fr.md) et [plan révisé](PLAN-REMPLACEMENT-FEMTO8.fr.md).

```bash
cmake --build output/pico8/build --target p8c -j4
d=$(mktemp -d output/audit8.XXXX)
cart=../m0boy/roms/pico8/Celeste/celeste.p8.png
sha256sum "$cart"
for m in fast precise; do
  mkdir "$d/$m"
  output/pico8/build/bin/p8c "$cart" -o "$d/$m" $(test "$m" = precise && echo --precise)
  cc -O2 -I../m0boy/targets/pico8/runtime -c "$d/$m/p8_gen.c" -o "$d/$m.o"
  grep -oE 'p8_(call|add_p|sub_p|mul_p|div_p)\(' "$d/$m/p8_gen.c" | sort | uniq -c
done
size "$d"/*.o
python3 -B - "$d" <<'PY'
from pathlib import Path
from tools.pico8_capture import generic_paths
import sys
for p in Path(sys.argv[1]).glob("*/p8_gen.c"):
    try: print(p, len(list(generic_paths(p.read_text()))))
    except ValueError as e: print(p, e)
PY
printf '%s\n' 'pico-8 cartridge // http://www.pico-8.com' 'version 41' '__lua__' 'function _update()' ' local x=1' ' x=x+2' ' result=x' 'end' > "$d/probe.p8"
output/pico8/build/bin/p8c "$d/probe.p8" -o "$d"
grep -nE 'fix32_add|p8_add_p' "$d/p8_gen.c"
```

Entrée SHA-256 de917d69c611a9895223fb5d7e52d7ae062d376f1da67ef877b8dfe31fcfa5d8. GCC 16.2.1, text/data/bss spécialisé 189212/4784/1376, précis 127281/2576/1376. generic_paths spécialisé échoue avec « non-contiguous generated site IDs », précis 3877. Sonde 2 opérations annoncées, une seule addition émise (site 4). Audit statique et compilation hôte uniquement. Aucune comparaison de trames, mesure dynamique ni validation ARM nouvelle. F0a à faire avant gel.

<a id="f0a"></a>
## 2027-01-01 — F0a, profil spécialisé validé sur hôte

deepeel 0ffbf444, m0boy b2fb1cfe, femto8 f9e5097. Modifications locales m0boy dans p8c.c, p8rt.c, p8rt.h et docs/PICO8.fr.md. Conflit préexistant de deepeel dans src/explore/auto.c laissé intact. Avant modification, copie locale de p8c.c et des exécutables disponibles dans output/pico8/f0a (SHA-256 de p8c 0434b87feaa7f89c76ff3c179cabb8d65e052504ec5804e56b09b73dbee2cd9a, m0recomp 9f9fe512e5908e05844d23bc1a634fe2c20c96d67a13dddea0373ce8068d294c). Référence source reproductible à partir de la révision m0boy indiquée.

Depuis deepeel, avec le build P01 et la bibliothèque DSY4 construits, reproduction des contrôles finaux :

```bash
cmake --build output/pico8/build --target p8c m0recomp -j6
python3 -B tests/pico8_sites.py
python3 -B tests/pico8_roots.py
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
d=output/pico8/f0a
mkdir -p "$d"
for m in fast precise; do
  opts=()
  if test "$m" = precise; then opts=(--meta-precise); fi
  output/pico8/build/bin/m0recomp ../m0boy/roms/pico8/Celeste/celeste.p8.png --target desktop -o "$d/$m" "${opts[@]}"
  for v in plain profile; do
    opts=()
    if test "$v" = profile; then opts=(--profile); fi
    python3 -B tools/pico8_capture.py "$d/$m" "$d/$m.$v.dsy" --frames 600 --input 30:16:10,90:2:180,120:16:8,170:32:5,300:1:100,350:17:12,460:2:130,510:32:6 "${opts[@]}" 2>"$d/$m.$v.log"
  done
  build/deepeel desync "$d/$m.plain.dsy" "$d/$m.profile.dsy"
  cc -O2 -I"$d/$m/src" -c "$d/$m/src/p8_gen.c" -o "$d/$m.o"
done
build/deepeel desync "$d/precise.plain.dsy" "$d/fast.plain.dsy"
size "$d"/*.o
nm "$d"/*.o | grep -E 'p8_(routes|paths|hits|site_stats)'
awk '/^ROUTE/{for(i=3;i<=8;i++)s[i]+=$i} END{for(i=3;i<=8;i++)print s[i]}' "$d/fast.profile.log"
```

- Le générateur compte la passe finale seulement (sonde 1, Celeste 30, précis 0). Le manifeste p8_paths remplace la recherche de helpers dans le texte C. Régénérer les anciens projets pour --profile. PATH dénombre les visites du chemin ordinaire après retrait des fusions réussies et primitives intégrées. Un helper peut lui-même comporter un accès rapide.
- ROUTE indique après l’index les visites de sites fusionnés validées (21 721), les échecs de champ (448) et de type (7 720) au début du groupe, les primitives intégrées réussies (37 294) et refusées (0), puis les éléments sautés (13 820). Un groupe comporte plusieurs sites. Les éléments sautés sont séparés des visites. Les 3 036 326 visites spécialisées et 3 163 584 précises ne mesurent pas le temps CPU. PATH call passe de 275 256 à 237 962. Les tests synthétiques forcent les deux issues de la primitive, une fusion interrompue, six éléments sautés et deux méthodes du même objet.
- Les trois desync Celeste sont identiques sur 600 images, tous domaines produits. Tests sites (2 images puis quatre fois 600, dont GC forcé), roots (600) et CTest 1/1 réussis, avec compilation PlatformIO META. Aucun flash ni chronométrage matériel. Hors profil aucun symbole de compteur recherché, tailles text/data/bss identiques à l’audit dans les deux modes.
- Échecs initiaux corrigés. Un argument superflu empêchait la compilation du générateur. Le profil forçait des accès lents dans p8_fld, p8_gets_p et set_field. La capture spécialisée plantait avec et sans profil sur les méthodes en ROM. Le domaine logic de desync représente désormais leur récepteur partagé comme une capture logique, sans déréférencer la poignée encodée. La sonde de test masquait le C du projet dans le dossier de compilation, désormais isolée. CTest a nécessité une relance avec accès au verrou ~/.platformio/platforms.lock.
- Prochaine étape F0b. Les identifiants de prototypes et l’ordre des globales dépendent encore du générateur. Les mesures de ce jour ne figent pas tout le corpus.

<a id="f0b1"></a>
## 1er janvier 2027 — F0b.1, versions et témoins négatifs DSY4 validés sur hôte

Deepeel f4ae542c, m0boy 1c6dc685, femto8 f9e5097, modifications F0a locales conservées. Changements de cette étape dans deepeel uniquement. Depuis la racine, avec les exécutables existants de F0a et les bibliothèques de capture locales, lancer les commandes suivantes.

```bash
python3 -Bu tests/pico8_desync.py
python3 -Bu tests/pico8_desync.py --contract-only
sha256sum build/deepeel output/pico8/build/bin/{m0recomp,p8c} build/desync/libdsy4.a
```

- Suite complète réussie, 31 projets générés, 600 trames par capture, reprises après 301 et 302 dont flip dans coresume avec et sans GC forcé. Après séparation du scénario mixte en contrôle rapide et ajout de la sélection stricte, ce scénario a été relancé seul avec succès. Journaux locaux dans output/pico8/f0b.
- Scénario mixte à 60 Hz, entrée 30:16:10, graine native 0, tas 65 536 octets, pile de 4 096 Val, GC toutes les 10 trames. GCC hôte -O2 natif et -O0 oracle. SHA-256 du DSY4 natif identique en passage initial, répétition et reprise à 301, e4c35e0852df81b4b448be34b7fd0106cefe610dade3254d98cb8f8a0f192664. Oracle 436fb00e2f1e14e06514454bb8cc2b654abb2ec4ae9a1d77b30027c86c8ebe7b. Ces empreintes de fichiers dépendent aussi de l’encodage DSY4.
- SHA-256 des outils dans l’ordre de la commande, bb771504b9c805f114db601f36d8c5f9b015c130db9e938184b2d48a83f6f2df, 8e48110a42923e4d05990da5c4c2e1fe26e57df0a84d6fb21f081a66a1ec0e28, 7b1aac1e8877c670d5d32f630bd7795dcd8bb64be843f8f706457a8faceea4a8, 4ab3094cc1094855d2ad12b1b7cb58fe35519e6486f99791b672389b761ac8e0.
- tests/pico8_fault.c lié uniquement au test mixte inverse un bit dans une copie à l’écriture. Les huit domaines et les deux blocs de versions donnent dix premières différences à la trame 302, +0000. Vérification supplémentaire avec la commande stricte de tools/pico8_compare.py sur les dix paires, code 1 pour chaque faute. Les perturbations par boutons et alias restent testées séparément.
- Sans filtre, desync annonce une égalité sur les blocs communs malgré quatre blocs absents chez femto8. Avec la liste native explicite, rejet attendu de cette paire (code 2, p8_native absent). Avec --femto, égalité sur 600 trames. Audio, graphe et racines restent réservés aux comparaisons natives. Aucun flash META ni mesure de vitesse dans cette étape.
- Suite F0b.2 dans le plan de remplacement. Ne pas geler les traces v1 avant stabilisation des identités.

<a id="f0b2"></a>
## 1er janvier 2027 — F0b.2, identités logiques v2 validées sur hôte

Deepeel f4ae542c, m0boy 1c6dc685, femto8 f9e5097. Modifications locales F0a et F0b.1 conservées. Dans m0boy, p8c.c émet les tables de liaisons et d’identités sous condition de compilation, docs/PICO8.fr.md documente la régénération. Dans deepeel, la capture native utilise ces tables et abandonne la construction des identités à partir des symboles f0…fN. Reproduction depuis deepeel avec les outils DSY4 de F0b.1.

```bash
cmake --build output/pico8/build --target p8c m0recomp -j6
python3 -B tests/pico8_identities.py
python3 -B tests/pico8_roots.py
python3 -B tests/pico8_roots.py --expect-missing
python3 -B tests/pico8_sites.py
python3 -Bu tests/pico8_desync.py
d=output/pico8/f0b2
mkdir -p "$d"
for m in fast precise; do
  opts=()
  if test "$m" = precise; then opts=(--meta-precise); fi
  output/pico8/build/bin/m0recomp ../m0boy/roms/pico8/Celeste/celeste.p8.png --target desktop -o "$d/$m" "${opts[@]}"
  cc -O2 -I"$d/$m/src" -c "$d/$m/src/p8_gen.c" -o "$d/$m.o"
  cmp "output/pico8/f0a/$m.o" "$d/$m.o"
  python3 -B tools/pico8_capture.py "$d/$m" "$d/$m.dsy" --frames 600 --input 30:16:10,90:2:180,120:16:8,170:32:5,300:1:100,350:17:12,460:2:130,510:32:6
done
python3 -B tools/pico8_compare.py "$d/fast.dsy" "$d/precise.dsy"
sha256sum output/pico8/build/bin/{m0recomp,p8c} "$d"/*.dsy
```

- SHA-256 m0recomp fc4b4e7ab63d66e150ae45b5a036041c66ffcd307eaffe28c308df6d402dfbae, p8c 4517152e0c86df1b57b25048765e12b91a287db4eddfffedd5980d20962eff6c. Celeste 30 Hz, graine native 0, tas 65 536 octets, pile de 4 096 Val, GC toutes les dix trames. Les deux traces ont le même SHA-256 be5df5d86bec6a43c67c52486ea27be89462e8e46b7b85a30b65089c9248157c. Desync identique sur les dix blocs. Objets hôte hors capture identiques octet par octet à F0a dans chaque mode, sans les symboles p8_bindings et p8_identities. Pas de mesure META.
- Fixture de 12 trames identique après permutation des symboles de fonctions, des tables, des indices de capture, des primitives et de la visite des globales. Trois erreurs séparées (échange des écritures x/y, inversion des rangs lexicaux, nom de capture altéré) donnent chacune une divergence logic à la trame 1 avec égalité des blocs communs.
- Roots sur 600 trames identique après déclaration explicite de l’équivalence obj/t dans la sonde témoin. Le mode --expect-missing réinjecte désormais l’omission dans le C temporaire. Desync indique gc_roots à la trame 1, +0005, 00 contre 04. Les tests sites et la suite desync complète passent (31 projets, dix fautes à la trame 302, reprises et GC forcé compris).
- Premier patch rejeté pour contexte documentaire incomplet, corrigé. Premier build échoué sur un accès direct à la longueur de TString, remplacé par strlen sur le nom d’identifiant. Les projets antérieurs sans tables doivent être régénérés. Limites de comparaison décrites dans le plan de remplacement, en particulier les piles suspendues et le maintien du rang lexical par le futur frontal.
- Suite F0c, inventorier le corpus local et obtenir deux captures reproductibles par scénario et mode, conserver les échecs. Les mesures de coût et le gel du lecteur restent à faire.

<a id="f0c1"></a>
## 1er janvier 2027 — F0c.1, répétabilité des cartouches réelles sur hôte

Deepeel 35756269, m0boy e03f6c3d, femto8 f9e5097. Modifications locales F0a–F0b.2 conservées, mêmes exécutables p8c et m0recomp que F0b.2. Les révisions intermédiaires de m0boy ne changent ni targets/pico8, ni le générateur PICO-8, ni targets/common/host. Ajouts deepeel dans tools/pico8_corpus.py, tools/pico8_compare.py et tests/pico8_desync.py. Depuis deepeel, avec les prérequis F0b.2 déjà construits et les cartouches hors dépôt dans ../m0boy/roms/pico8.

```bash
python3 -Bu tools/pico8_corpus.py > output/pico8/f0c-real2.log 2>&1
d=$(head -1 output/pico8/f0c-real2.log)
python3 -B tools/pico8_compare.py "$d/0/fast/held-0.dsy" "$d/0/precise/held-0.dsy" --frames 30000
python3 -B tools/pico8_compare.py "$d/0/fast/held-0.dsy" "$d/0/femto/held-0.dsy" --frames 30000 --femto
python3 -Bu tests/pico8_desync.py --contract-only
```

- Inventaire récursif des .p8 et .p8.png dans ce répertoire, deux PNG, aucune exclusion. Chaque lancement crée un répertoire local distinct. results.jsonl conserve les chemins, SHA-256 des outils, cartouches et captures répétées, entrées, durées, comparaisons et erreurs. Projets desktop standard et --meta-precise, capture native -O2 sans profil, ancien oracle -O0. Graine 0, 30 Hz, budgets natifs de F0b.2, sans reprise. Les 600 trames utilisent INPUT de P01. Le scénario long de Celeste maintient le masque 18 dès la trame 0.
- Premier essai f0c.h4mp1d_c, natifs reproductibles, compilation de l’oracle en échec faute de m0_host_util.h. Utilisation du répertoire commun de m0boy après vérification par cmp de l’identité de l’en-tête avec celui du projet. Avertissements de Practice Mod sur k_inc et k_dec lus sans définition. La couverture de ces appels reste inconnue.
- Une trace de 599 trames contre 600 donne un succès desync sur le préfixe de 599. L’option --frames 600 refuse ce résultat (code 1). Le contrôle porte sur la durée comparée. Pour chaque répétition, le corpus vérifie également le SHA-256 de la totalité des deux fichiers.
- Second essai f0c.0dn_qv09 réussi. 18 captures, 9 paires identiques octet par octet, 6 comparaisons entre modes réussies sur la durée prévue. Les deux natifs s’accordent sur dix blocs et l’oracle sur les six communs. Après mutualisation du contrôle de durée dans verify, les deux commandes longues ci-dessus et la comparaison fast/femto de Practice Mod sur 600 trames passent. Le test --contract-only passe, durée et dix fautes à la trame 302 comprises.
- F0c.1 validée sur hôte. Aucun changement de code livré ni mesure de gain, aucune META flashée. Suite F0c.2, figer les empreintes des scénarios synthétiques et des graines fixes. Les sorties du lecteur et les coûts restent à relever avant F1.

<a id="f0c2"></a>
## 1er janvier 2027 — F0c.2, empreintes synthétiques sur hôte

Deepeel 256e663e, m0boy e74d58ac, femto8 f9e5097, modifications locales F0 conservées. Aucun changement de targets/pico8, recompiler/src/system/pico8 ou targets/common/host entre les révisions m0boy de F0c.1 et F0c.2. Mêmes exécutables de conversion que F0b.2. Depuis deepeel, avec les prérequis F0c.1.

```bash
python3 -Bu tests/pico8_synthetic.py >output/pico8/synth2.log 2>&1
python3 -Bu tests/pico8_desync.py >output/pico8/synth-desync.log 2>&1
sha256sum tests/pico8_f0.json
```

- Les 34 sources extraites de tests/pico8_desync.py sont identiques aux 34 sources de HEAD, ordre compris. Premier contrôle de l’extraction interrompu sur la réécriture de la source initiale (original), puis réussi en excluant cette réécriture. La suite et le banc partagent cartridges(). Le pilote de tools/pico8_corpus.py est commun aux deux corpus. Son entrée --roms sur un répertoire temporaire contenant uniquement mixed.p8 passe aussi avec les entrées variées P01 (synth-helper.log).
- 600 trames par source avec 30:16:10, plus trois variantes de mixed ajoutant un appui à 100 pendant une trame (16, 32 ou 7). Cinq programmes de tests/pico8_random.py, graines 1 à 5, 18 fonctions, 30 trames sans entrée. Même configuration hôte que F0c.1, cadence selon cartouche inscrite dans fps. Deux captures par scénario et par mode, GC normal sans restauration. Les fautes artificielles, reprises et collectes forcées restent des contrôles séparés de pico8_desync.
- Premier passage (synth.log, synthetic.apa40i33), 252 captures, 126 paires identiques en DSY4 et 84 comparaisons desync réussies, dix blocs entre natifs et six avec femto8. Le vérificateur a quitté avec le code 1 en l’absence des 165 empreintes initiales. Après contrôle des résultats, copie du manifeste produit dans tests/pico8_f0.json, SHA-256 bff3dd185d33fd70fb9c6289bedb0bbd4e34e0b96218ddde8b09517042375c93. Les clés simples désignent les 39 sources, les autres la trace entière par source/scénario/mode. Une différence de sérialisation peut modifier une empreinte même à contenu logique égal. Comparer les traces locales avec desync avant toute révision du manifeste.
- Second passage indépendant (synthetic.c6vwrtok), 165 empreintes vérifiées, sortie 0. Suite desync complète réussie, dix fautes localisées à la trame 302, reprises et GC forcé compris. Aucun code livré modifié, aucun gain de performance revendiqué, aucune META flashée. F0c.2 validée sur hôte.
- Suite F0c.3, figer les sorties et les erreurs de l’ancien lecteur avant F1, puis mesurer les coûts.

<a id="f0c3"></a>
## 1er janvier 2027 — F0c.3, sorties brutes du lecteur historique sur hôte

Deepeel a52125f4, m0boy 9f4fbd8a, femto8 f9e5097, modifications locales F0 conservées. Aucun changement de recompiler/src/system/pico8 entre e74d58ac et 9f4fbd8a. Depuis deepeel, avec la construction Ninja P01, clang x86-64-v3 et les deux PNG locaux.

```bash
python3 -Bu tests/pico8_reader.py >output/pico8/reader3.log 2>&1
d=$(head -1 output/pico8/reader3.log)
cat "$d/tools.json"
sha256sum tests/pico8_reader_f0.json
```

- Sonde hôte tests/pico8_reader.c liée à libm0boy_p8_femto8.a (SHA-256 f329d56e253c21733076d4d999cdcb034237933b0b28d2174e44a42cad8a5853), même préparation des NUL et mêmes tailles de tampons que p8c. Capture de la chaîne C avant build_source, sans le zéro terminal, et des 0x4300 octets utiles. L’option --lua injecte déjà le prélude. Aucun changement au générateur ou au jeu.
- Deux processus indépendants par entrée, comparaison octet par octet du statut, des sorties et des diagnostics. Les fichiers bruts restent dans output. Premier essai reader1.log sans manifeste, chemins absolus variables dans quatre diagnostics. Second essai reader2.log après normalisation de la racine dans le manifeste, code 1 attendu pour les références absentes. Après vérification, copie de synthetic.json dans tests/pico8_reader_f0.json (SHA-256 8e25fc25d1e776e4b63d56274062c9141938827bf069e22b63801968b015b38b). Troisième essai reader.4q83x01l, code 0, 48 cas synthétiques vérifiés. cmp des deux derniers local.json réussi. Sources des deux PNG de 29 306 et 34 476 octets. Vérification complémentaire par extraction des entiers du premier tableau de src/p8_cart.c des projets fast F0c.1 et F0c.2, 41 images sur 41 identiques à cart.bin.
- Sur les 39 programmes et neuf cas supplémentaires, cinq refus (fichier vide, mauvais en-tête texte, faux PNG, PNG tronqué, inclusion absente). Inclusion valide et NUL échappé vérifiés. La syntaxe Lua invalide passe le lecteur, son rejet appartient au frontal. L’en-tête texte tronqué à 24 octets passe aussi avec source vide. F1 devra le refuser explicitement. Les deux PNG réels ne démontrent pas la couverture des deux formats de compression. Prévoir des témoins dédiés en F1.
- F0c.3 validée sur hôte. Aucun firmware modifié ou flashé. Suite F0c.4, établir les coûts par cartouche avant F1.

<a id="f0c4a"></a>
## 1er janvier 2027 — F0c.4a, instructions par trame sur hôte

Deepeel aa7ccaeb, m0boy 0db5129c, femto8 f9e5097, modifications locales F0 conservées. Projets desktop produits en F0c.1 et F0c.2, aucun changement de targets/pico8 ou recompiler/src/system/pico8 entre 9f4fbd8a et 0db5129c. Depuis deepeel, Linux 7.2.9-arch1-1, Ryzen 7 PRO 6850H, GCC 16.2.1 -O2, tas 65 536 octets, pile de 4 096 Val.

```bash
python3 -Bu tools/pico8_cost.py output/pico8/f0c.0dn_qv09 output/pico8/synthetic.c6vwrtok >output/pico8/cost.log 2>&1
d=$(head -1 output/pico8/cost.log)
python3 -B tools/pico8_cost_csv.py "$d/results.json" >docs/platform/pico8/F0-instructions.csv
```

- Pour recréer les répertoires locaux, reprendre F0c.1 et F0c.2. Chaque processus mesure les instructions utilisateur du thread appelant via perf_event_open, compteur épinglé, rejet du multiplexage. Trois paires par scénario, ordre inversé à la deuxième. Huit tâches concurrentes. Sonde dans le pilote de capture seulement, surcoût des bornes de lecture inclus. Prudence sur les appels très courts. Aucun temps mural ou cycle ARM déduit.
- [Table complète](F0-instructions.csv) en instructions par image. Cartouches 0 et 1 pour Celeste et Practice Mod, autres identifiants selon F0c.2. game inclut p8_frame avec rendu et GC interne, audio mesure p8_audio_render, gc la collecte supplémentaire du banc toutes les dix images, total leur somme par image. Hors démarrage, préparation des entrées, sérialisation et transfert écran. mean désigne la médiane des trois moyennes, spread leur étendue. Après médiane des trois passages à chaque trame, median donne la médiane temporelle, peak le maximum et frame sa première position à partir de 1. worst conserve le pire relevé brut.
- Essai initial mixed sur dix trames puis cost.llc0_bdz, 41 cartouches, 45 scénarios, 90 lignes, 270 captures et 321 300 trames. Chaque passage vérifié par deepeel desync sur les dix domaines contre la première trace de son mode après contrôle SHA-256 de la référence. Aucun écart. Contrôle sans sonde `python3 -Bu tests/pico8_desync.py --contract-only` réussi, fautes à 302.
- Total fast contre precise, Celeste varied 258 993 contre 335 909 (−22,90 %), held 314 834 contre 400 720 (−21,43 %), Practice Mod varied 290 413 contre 371 926 (−21,92 %). Pic médian held à la trame 12 440, 2 185 770 contre 2 478 369. Sur game seul, meta_flip coûte 11,6 instructions supplémentaires (+0,52 %) en spécialisé, à examiner avec les suspensions. L’audio varie par paliers de 42 instructions par image entre processus, garder les petits écarts totaux en observation.
- Piste à mesurer après F0, éliminer l’appel externe à p8_gen_callbacks quand sa définition est vide (40 cartouches sur 41 en fast). Conserver le rafraîchissement dynamique pour env et les chemins de reprise. Aucun changement livré ni flash. Suite F0c.4b, tailles liées sur META, puis compléter la ventilation logique/rendu, transfert et mémoire avant de fixer les budgets.

<a id="f0c4b"></a>
## 1er janvier 2027 — F0c.4b, tailles des firmwares META

Deepeel aa7ccaeb avec travaux F0 locaux, m0boy 0db5129c avec instrumentation F0 désormais commitée dans 73f17d82, femto8 f9e5097. Depuis deepeel, mêmes entrées qu’en F0c.4a. PlatformIO Atmel SAM 9.0.0, GNU Arm 7.2.1, -O2, application à 0x4000.

```bash
for i in 1 2; do
  python3 -Bu tools/pico8_meta.py output/pico8/f0c.0dn_qv09 output/pico8/synthetic.c6vwrtok >"output/pico8/meta-run$i.log" 2>&1 || break
done
cmp "$(head -1 output/pico8/meta-run1.log)/sizes.csv" "$(head -1 output/pico8/meta-run2.log)/sizes.csv"
```

- Premier essai mixed bloqué par le cache PlatformIO en lecture seule, réussi hors bac à sable. Le .bin mixed fast sans carte de liaison est identique à celui avec -Wl,-Map,firmware.map. Les deux premiers lots ont interrompu la file sur le refus de mem. Reprise des projets sans carte de liaison dans les mêmes répertoires avec le traitement des dépassements RAM de tools/pico8_meta.py. La commande ci-dessus reproduit désormais les lots complets. Avertissements de strict aliasing dans pin_keys et forward_block à examiner avant de modifier les accès du GC.
- [Mesures en octets](F0-meta.csv), identifiants de F0c.4a. Flash du .bin vérifiée contre les sections ELF, rodata additionne les entrées .rodata* de la carte après élimination, text_other inclut le reste de .text, vecteurs et alignements compris. RAM statique égale à data + bss + noinit. free_ram ne garantit pas la place de la pile C. Les refus gardent les tailles RAM de la carte et laissent les champs flash vides.
- Celeste fast 212 224 contre 168 840 octets en précis (+43 384), RAM 30 416 dans les deux cas. Practice Mod 229 432 contre 186 388 (+43 044), RAM 30 608. Marge statique minimale sur ces deux jeux de 16 328 en flash et 2 160 en RAM. Deux sites d’appel à p8_gen_callbacks dans le désassemblage de Celeste fast malgré la définition vide.
- Les deux modes dépassent la RAM de 14 144 octets pour spr, sspr et writes, de 21 568 pour mem. Les cartes montrent 17 152 octets de p8_cart mutable, plus 7 424 de mem_ram pour mem. Piste de spécialisation, borner les écritures prouvées et conserver en flash les zones immuables, en respectant les alias entre carte, sprites et accès mémoire. Ne pas diminuer le tas pour masquer les dépassements.
- meta.oybmigtl et meta.ra790zav, deux CSV identiques sur 82 lignes de données, 74 binaires identiques octet par octet. Aucun symbole des compteurs ou des identités de capture détecté par arm-none-eabi-nm. F0c.4b validée pour la mesure de liaison, aucun flash ni essai matériel. Suite F0c.4c, séparer logique et rendu sur hôte.

<a id="f0c4c"></a>
## 1er janvier 2027 — F0c.4c, coût des rappels sur hôte

Deepeel bf35c7cc avec sondes locales, m0boy 73f17d82, femto8 f9e5097. Depuis deepeel, mêmes projets et compteur Linux qu’en F0c.4a.

```bash
python3 -Bu tools/pico8_cost.py --phases output/pico8/f0c.0dn_qv09 output/pico8/synthetic.c6vwrtok >output/pico8/phases.log 2>&1
d=$(head -1 output/pico8/phases.log)
python3 -B tests/pico8_phases.py "$d"
python3 -B tools/pico8_cost_csv.py "$d/results.json" >docs/platform/pico8/F0-phases.csv
python3 -B tools/pico8_cost_csv.py output/pico8/cost.llc0_bdz/results.json | cmp - docs/platform/pico8/F0-instructions.csv
python3 -Bu tests/pico8_desync.py --contract-only
```

- [Table des instructions par image](F0-phases.csv), mêmes statistiques que F0c.4a. Copie instrumentée de p8main.c dans le seul banc. update et draw incluent la sélection du rappel, le test nil, les reprises et tout le travail effectué dans ce rappel, y compris le dessin dans update. other est le reste de p8_frame calculé avant agrégation, dont entrées, GC intertrame, reprise du programme principal, initialisation en cours de jeu et frais de mesure. Le démarrage avant la première trame reste exclu. Une sortie par run() ferme la mesure avant boot(), chemin non couvert par les trois tests ciblés.
- Contrôle phases réussi sur les trois répétitions des deux modes. Première image déjà présentée, puis cycle update seul, les deux rappels, draw seul. explicit reste entièrement dans other et callbacks paie la sélection même sans fonction de mise à jour. Contrat sans sondes réussi avec fautes à 302. CSV F0c.4a reproduit à l’identique depuis son JSON.
- cost.6ltzz8gu, 270 captures, 321 300 trames, 45 scénarios, dix domaines identiques aux références de chaque mode via deepeel desync. Sur les trois scénarios réels, la ventilation ajoute environ 214 instructions par image à game. Conserver F0c.4a pour les totaux, surtout pour les rappels courts.
- En fast, draw représente 78 % de game sur Celeste varied, 72 % sur held et 81 % sur Practice Mod. Sur held, 208 488 instructions de dessin contre 264 342 en précis. À l’inverse, sur la trame 28 350, pic de game fast, update consomme environ 1,80 million sur 2,11 millions. Cibler les sites de draw pour le débit moyen et les appels et allocations de update pour les pointes. Étudier la suppression de la sélection update60 et des appels vides quand leur absence est prouvée, en préservant les suspensions et les changements dynamiques de rappel.
- Aucun changement au binaire livré, aucun flash. Suite F0c.4d, isoler conversion et transfert sur META, puis pics mémoire avant F1.

<a id="f0c4d"></a>
## 1er janvier 2027 — F0c.4d, conversion et transfert META sous gm0

Deepeel bf3be3a7 avec sondes locales, m0boy 73f17d82, gm0 dd475c0, femto8 f9e5097. Depuis deepeel, reprendre les firmwares de F0c.4b, sans les recompiler.

```bash
python3 -Bu tools/pico8_lcd.py output/pico8/meta.oybmigtl >output/pico8/lcd2.log 2>&1
d=$(head -1 output/pico8/lcd2.log)
cp "$d/summary.csv" docs/platform/pico8/F0-lcd.csv
```

- Instrumentation d’une copie temporaire de gm0 uniquement. Deux premières ancres de démarrage ambiguës refusées, puis sélection de l’entrée SDL native. Premier lot lcd.fvh5uy5q, deuxième lot lcd.0lqgahdl avec décompte des octets SPI. Trois paires de passages par jeu, ordre inversé au deuxième passage. Sans entrée, 120 premières images du jeu, palette écran standard uniquement. Contrôles sur chaque trame de 128 appels de conversion, 32 768 octets et 16 384 pixels dans le deuxième lot.
- La sonde développe les indices de p8_screen en RGB565 à l’entrée de draw_screen. À l’entrée suivante, elle prélève la zone centrale de 128 × 128 sur l’écran émulé et rétablit l’ordre RVB. Comparaison par deepeel desync du domaine rgb565 entre source et écran puis contre le premier écran fast du même jeu, durée exigée. Le contrôle porte sur l’image achevée, sans détecter un déchirement transitoire.
- [Cycles du modèle](F0-lcd.csv). conversion additionne les durées de feed jusqu’à l’entrée de m0_lcd_send_rows, préparation et interruptions comprises. display va de draw_screen au dernier pixel, pixels du premier au dernier pixel, period entre deux draw_screen. wire additionne les durées des octets DMA selon le débit SPI modélisé. Ces intervalles se recouvrent. Même agrégation que F0c.4a. gm0 utilise ici 48 000 ticks par ms, indépendamment de la demande d’overclock du projet. Ne pas transposer les durées à la console ni au modèle de P03y.
- Chaque lot a vérifié 1 440 images sans divergence. Les quatre métriques communes aux deux CSV sont identiques. Celeste fast, 77 834 cycles de conversion, 654 489 de présentation dont 524 288 pour les octets SPI. Practice Mod fast, 79 789 et 656 990 pour le même volume. Piste à mesurer après F0, préparer la ligne suivante pendant le DMA pour réduire les intervalles au prix de 256 octets supplémentaires. La lecture anticipée doit préserver la protection de p8_screen et le partage du bus avec les boutons.

### F0c.4d sur la META physique

META m0boy 2341:804d sur /dev/ttyACM0 hors bac à sable. Flash autorisé par le propriétaire, un seul firmware de test Celeste fast. Depuis deepeel, avec cette console seule.

```bash
python3 -Bu tools/pico8_lcd_board.py output/pico8/meta.oybmigtl/0/fast >output/pico8/board.log 2>&1
fw=$(head -1 output/pico8/board.log)/.pio/build/meta/firmware
python3 ../m0boy/tools/meta-usb.py --port /dev/ttyACM0 flash "$fw.bin"
# Attendre la fin des 360 présentations puis lire les compteurs figés.
python3 ../m0boy/tools/meta-usb.py read --elf "$fw.elf" p8_lcd_probe 112 >output/pico8/board-read.log
python3 -B tools/pico8_lcd_board.py --report output/pico8/board-read.log >docs/platform/pico8/F0-lcd-meta.csv
```

- lcd-board.r9_vs46c, flash 212 532 octets (+308), RAM 30 544 (+128). Désassemblage de feed vérifié avec arm-none-eabi-objdump -dC. bossac a vérifié les 3 321 pages à partir de 0x4000. Deux premières lectures USB sans réponse, ensuite deux relevés complets identiques par détection automatique. Le firmware instrumenté reste installé.
- [Trois fenêtres consécutives de 120 présentations](F0-lcd-meta.csv), 46 080 lignes, aucun appui injecté. Réglages CPU 72 et LCD 36, SysTick 70 000 cycles/ms selon OC_MHZ. conversion_ms additionne par image les intervalles SysTick autour de screen_row (au plus un rebouclage par ligne), display_ms couvre le lancement jusqu’au rappel de fin du dernier DMA selon m0_micros. Les moyennes incluent les sondes et les interruptions. Aucune mesure électrique du bus ou de la dalle. peak_cycles et peak_us sont les maxima par image, les positions partent de 1.
- Médiane des trois moyennes, conversion 1,18645 ms et présentation 13,26997 ms, étendues respectives 0,000125 et 0,000409 ms. Pire présentation 13,276 ms à l’image 214. Conversion incluse dans la présentation, qui chevauche le calcul suivant. Les bornes diffèrent légèrement de gm0. Fidélité des pixels vérifiée uniquement sur émulateur. Ni palette remappée ni mode 60 Hz testés ici. Aucun changement dans les sources du firmware de production. Suite F0c.4e, mesurer piles C et Val et tas.

<a id="f0c4e"></a>
## 1er janvier 2027 — F0c.4e, mémoire des firmwares META sous gm0

Depuis deepeel fc10c954, m0boy 73f17d82, gm0 dd475c0, femto8 f9e5097. Mêmes binaires F0c.4b et même scénario que F0c.4d.

```bash
python3 -Bu tools/pico8_lcd.py output/pico8/meta.oybmigtl
d=output/pico8/lcd.rcbjo49a
cmp "$d/summary.csv" docs/platform/pico8/F0-lcd.csv
cp "$d/memory.csv" docs/platform/pico8/F0-memory.csv
for f in "$d"/*/panel.dsy; do
  build/deepeel desync "$f" "output/pico8/lcd.0lqgahdl/${f#"$d"/}" --domain rgb565
done
```

- Premier essai lcd.hl8oq1jp arrêté au contrôle de p8_top avant initialisation des données en SRAM. Mesurer Val dès p8_heap_init. Le minimum de SP est suivi dès le démarrage, interruptions incluses. Marge entre __end__ et ce minimum. Val compte les cases de huit octets publiées dans p8_top en mémoire et ignore les temporaires en registres.
- [Résultats](F0-memory.csv) du démarrage à l’entrée du dessin écran suivant les 120 présentations, calcul de la trame suivante inclus. Trois passages identiques par mode et jeu, dispersion nulle des compteurs. 1 440 images validées par desync, douze comparaisons supplémentaires avec F0c.4d identiques sur 120 images chacune. CSV des cycles inchangé.
- Retours de alloc_imm et alloc_buf repérés par LR, volumes cumulés par catégorie en octets de blocs réellement réservés, en-têtes et bourrage compris. Parcours des deux régions avant et après chaque p8_gc et en fin de test, trous exclus. Contrôle du cumul avant collecte et en fin de test et du nombre de retours contre p8_gc_count. post_gc_peak est le maximum occupé en sortie de collecte, y compris les collectes de compactage. Le pic avant récupération des blocs morts ne donne pas la taille minimale du tas.
- Celeste (0), 984 octets de pile C, marge 1 368, 27 Val sur 72 et 17 collectes dans les deux modes. Practice Mod (1), 54 Val, marge 808 en fast et 760 en precise. Fast réduit le pic après collecte de 8 576 à 6 444 octets et les collectes de 48 à 41. Le tas atteint 17 404 sur 17 408 octets sauf Practice precise qui le remplit.
- Priorité de spécialisation à tester après analyse d’échappement, les variables capturées (UpV) représentent à elles seules 49 824 et 75 048 octets cumulés en fast. Préserver le partage des captures modifiables et la fermeture des cases. La seconde recherche dans p8_upval_find reste nécessaire si une collecte a pu modifier la liste. Aucun changement de production. Mesures émulées sans entrée, sans garantie sur les autres parcours ni sur console physique.

<a id="f1a"></a>
## 1er janvier 2027 — F1a, lecture autonome des cartouches texte

Depuis deepeel 20986e1d, m0boy a483806c → 1ee2b529, femto8 f9e5097 utilisé comme témoin exécutable. Références publiques [format texte](https://pico8wiki.com/index.php?title=P8FileFormat) et [P8SCII](https://pico8wiki.com/index.php?title=P8SCII).

```bash
cmake --build output/pico8/build --target p8c m0recomp -j4
python3 -B tests/pico8_reader.py
python3 -B tests/pico8_text.py --p8c output/pico8/build/bin/p8c
python3 -Bu tests/pico8_desync.py --contract-only
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
```

- p8c et m0recomp utilisent p8_text.c pour .p8 et .P8. Aucun repli sur erreur. Comparaison explicite via p8c --legacy-reader. Le nouveau lecteur C11 se compile seul. Le PNG et la compilation Lua utilisent encore femto8. Le lecteur ne fait partie d’aucun firmware. Réserver séparément le volume du préambule dans le tampon hôte évite de couper les sources longues.
- reader.71be2y16 a reproduit les 48 empreintes historiques, avec les deux PNG locaux acceptés en plus. text.zkznm1ys a contrôlé les 46 cas texte, 42 images de 0x4300 octets et sources identiques aux empreintes F0c.3, trois refus reproduits et rejet volontaire du fragment truncated.p8. Sur les 41 sources compilables, les trois fichiers p8_gen.c, p8_cart.c et p8_gen_config.h sont identiques octet pour octet en fast et precise entre lecteurs, soit 246 comparaisons. Aucun changement de coût du C émis sur ces cas.
- Test complémentaire des sections, graphismes, drapeaux, carte, effets et musique, inclusions imbriquées, glyphes, CRLF, neuf entrées invalides, absence de repli et source de 131 071 octets avec préambule. Premier essai text.7t7at7g6 interrompu par LeakSanitizer sans ptrace. Contrôles ASan et UBSan actifs avec codes de sortie distincts des refus, détection des fuites désactivée. DSY4 retrouve les fautes à la trame 302. Premier ctest bloqué par le cache PlatformIO en lecture seule, relance hors bac à sable réussie en 14,52 s.
- Limites du périmètre validé. Corpus texte synthétique, lignes de données de largeur complète, section Lua requise, inclusions locales de confiance de fichiers Lua et cartouches texte entières, sans sélection d’onglet. Profondeur 16, lecture cumulée 1 Mio, sortie strictement inférieure à 128 Kio. Couverture des glyphes non exhaustive. Aucun flash. Suite F1b, extraire les octets des PNG indépendamment et vérifier image mémoire et flux compressé avant les deux décompresseurs.

<a id="f1b"></a>
## 1er janvier 2027 — F1b, extraction PNG autonome

Depuis deepeel eedc27a0, m0boy 1ee2b529 → 69a573dc. [Disposition publique des octets](https://pico8wiki.com/index.php?title=P8PNGFileFormat). Commande à la racine de deepeel, `python3 -B tests/pico8_png.py` avec Pillow, clang C11, ASan et UBSan, détection des fuites désactivée comme en F1a, zlib et témoin exécutable F0c.3.

- Premier passage png.znukcrwt réussi avec avertissement Pillow. Second passage png.pen5q92l sans avertissement après passage à tobytes et ajout du cas sans compression. Les 32 800 octets extraits concordent avec Pillow pour deux jeux locaux, une cartouche construite avec tous les octets et cinq rotations des filtres PNG avec IDAT fractionné. Les 17 152 octets mémoire concordent avec le témoin sur les deux jeux et la cartouche construite, dont la source brute est aussi vérifiée. Celeste version 21, préfixe 00707861727a1f54. Practice Mod version 29, préfixe 0070786186ac2635.
- 28 refus contrôlés dont troncatures, CRC, dimensions, format, filtre, ordre des blocs, flux zlib trop court, trop long ou suivi de données. Profil accepté limité à RGBA8 non entrelacé 160 × 205, entrée au plus 1 Mio, métadonnées auxiliaires ignorées après contrôle structurel et CRC. Décompression bornée, reconstruction en place, zlib avec uncompress2 requis.
- Module hôte compilé isolément par le test. Aucun changement de firmware ni du convertisseur livré. F1c doit décompresser les sources, intégrer le module à p8c et m0recomp et comparer au témoin. Les deux jeux utilisent pxa, prévoir un cas synthétique pour l’ancien format.

<a id="f1c"></a>
## 1er janvier 2027 — F1c, lecteur PNG par défaut

Depuis deepeel 6cff075b, m0boy 69a573dc → 1a5725b2. Implémentation d’après le [format PNG public](https://pico8wiki.com/index.php?title=P8PNGFileFormat). Commandes à la racine de deepeel.

```bash
cmake --build output/pico8/build --target p8c m0recomp -j4
python3 -B tests/pico8_code.py
python3 -B tests/pico8_text.py --p8c output/pico8/build/bin/p8c
python3 -B tests/pico8_png.py
python3 -B tests/pico8_reader.py
python3 -B tests/pico8_desync.py --contract-only
ctest --test-dir output/pico8/build -R '^pico8_native_end_to_end$' --no-tests=error --output-on-failure
```

- p8c et m0recomp passent par les lecteurs autonomes par défaut. L’ancien lecteur reste accessible par --legacy-reader, sans repli automatique. La dépendance à femto8 demeure pour compiler le Lua et lier le témoin. Code hôte uniquement, aucun flash.
- code.irevc_bn sous ASan et UBSan sans détection de fuites. Deux jeux locaux pxa (29 306 et 34 476 octets de source) et trois PNG synthétiques (brut, :c: avec copie, pxa avec bloc littéral et copie chevauchante). Sources et mémoire identiques au témoin. En fast et precise, 30 fichiers identiques sur 30, aucun gain ni surcoût dans le C généré. 14 flux invalides refusés par le module isolé et p8c. Premiers essais corrigés dans le banc de test, inclusion de stdint.h et indice du signe égal dans la fixture classique (51, les indices 50 et 49 produisaient respectivement + et > chez les deux lecteurs).
- Régressions texte et PNG F1a/b vertes, 48 cas historiques reproduits, fautes DSY4 localisées à la trame 302, test de bout en bout avec cache PlatformIO accessible réussi en 13,90 s. Avertissements historiques k_inc et k_dec sur Practice Mod.
- Validation limitée au corpus disponible, sans jeu réel au format classique. Les sources compressées contenant un NUL sont refusées pour éviter une troncature par la chaîne C. Les données brutes s’arrêtent au premier NUL. Pas de garantie de détection des modifications qui restent syntaxiquement valides. Suite F2, isoler le lexer et tester d’abord les littéraux 16.16 sur leurs frontières.
- Reprise et revalidation le même jour par un second agent, depuis deepeel 6cff075b et m0boy 1a5725b2. Build neuf clang sans LTO (`-DM0BOY_LTO=OFF`, `-j2`) dans un dossier désigné par la nouvelle variable `PICO8_WORK` (défaut inchangé, `output/pico8`). Les six commandes ci-dessus réussissent : 30 fichiers identiques, 14 refus, 28 refus PNG, 48 cas historiques, fautes à la trame 302, bout en bout 13,88 s avec les firmwares META et Pokitto. Aucun écart avec les résultats annoncés.

<a id="f2"></a>
## 1er janvier 2027 — F2, lexer du dialecte

Depuis deepeel (commit F1c), m0boy 1a5725b2. Nouveau `p8_lex.c`/`p8_lex.h` dans m0boy, écrit d'après le manuel PICO-8, le manuel Lua 5.2 et le comportement observé de l'ancien compilateur utilisé en boîte noire (`tests/pico8_lex_witness.c`). Aucune source de femto8 ouverte pour ce travail. Pas encore relié à p8c : il le sera avec l'analyseur (F3).

```bash
export PICO8_WORK=/run/media/m/Windows/nights/build/pico-work
python3 -B tests/pico8_lex.py --witness
python3 -B tests/pico8_lex.py --witness --seed 2
```

- Comportements repris du témoin : pas d'exposant ; littéral décimal arrondi en double puis tronqué en 16.16 (`0.99999999999999999999` vaut 1, au-delà de 2^47 le résultat vaut 0), partie entière modulo 65536 ; littéraux hexadécimaux et binaires exacts, tronqués ; `\* \# \- \| \+ \^` valent 1 à 6 ; octets 16 à 31 et 127 à 255 lettres d'identifiant ; commentaires `//` sans forme longue ; `!=` équivalent à `~=`.
- Contrôle : 13 flux de tokens (cas ambigus `%`, `\`, `^^`, `?`, fins de ligne, glyphes), 27 nombres, 9 chaînes, 17 refus avec ligne et colonne, sous ASan et UBSan. Avec témoin, graines 1 et 2 : environ 39 500 littéraux aléatoires d'accord par graine (acceptation, refus et bits) ; 41 sources (39 synthétiques, 2 cartouches locales, préambule compris), 6 714 littéraux identiques et bytecode identique, numéros de ligne compris, après re-sérialisation token par token.
- Limites : le rôle d'une fin de ligne (`if` et `while` courts, `?`) est seulement signalé par un drapeau sur le token, la grammaire le tranchera en F3. L'octet NUL dans une chaîne est conservé ; la chaîne source vient d'un lecteur qui s'arrête au premier NUL. Aucun changement de firmware, aucun flash.

<a id="f3"></a>
## 1er janvier 2027 — F3, analyseur vers arbre syntaxique

Nouveau `p8_parse.c`/`p8_parse.h` dans m0boy : grammaire Lua 5.2 et ajouts PICO-8, nœuds dans un tableau (l'indice d'un nœud est un identifiant de site stable), contrôles de `break`, `goto`, étiquettes, `...` et cibles d'affectation, erreurs avec ligne et colonne, profondeur bornée. Écrit sans ouvrir les sources de femto8 ; les règles des formes courtes viennent de sondes en boîte noire (`tests/pico8_lex_witness.c`, modes `shape` et `list`). Le lexer ne marque plus une fin de ligne située dans un commentaire long. Pas encore relié à p8c.

```bash
export PICO8_WORK=/run/media/m/Windows/nights/build/pico-work
python3 -B tests/pico8_parse.py --witness
```

Règles retenues : un `if` ou `while` est court quand la condition commence par `(` (éventuellement indexée), n'est suivie ni de `then` ni de `do`, et que le corps commence sur la ligne du mot-clé ; le corps et le `else` finissent avec la ligne. `?a,b` est un appel du `print` visible et doit finir sa ligne. L'affectation composée évalue sa cible une seule fois.

Contrôle passé, sous ASan et UBSan : 33 équivalences (formes courtes, priorités), 51 refus avec leur ligne, 50 000 suites de tokens et sources mutées sans plantage. Avec témoin : 3 241 sources (41 du corpus, 200 programmes à graine, 3 000 expressions aléatoires) réécrites depuis l'arbre en formes longues parenthésées donnent un bytecode identique ; sur 50 113 fragments, aucun n'est accepté par le seul analyseur.

Écarts voulus avec le témoin :

- Formes courtes imbriquées (`if (a) if (b) x=1`) : l'ancien compilateur oublie la fin de ligne de la forme extérieure après celle de la forme intérieure ; les lignes suivantes restent alors dans le bloc, et un `else` ou un `end` y est accepté. Ici les deux finissent avec la ligne. Aucune source du corpus n'en dépend. Les 14 fragments acceptés par le seul témoin relèvent de ce cas.
- `f()+=1` et `(a)+=1`, acceptés par le témoin sans rien affecter, sont refusés.
- `if (a) --[[fin de ligne]] b=1` est accepté ici, refusé par le témoin.

Défauts observés dans l'ancien compilateur, sans effet sur la nouvelle chaîne : la constante `print` créée pour `?` est parfois illisible dans le prototype (chaîne probablement libérée trop tôt) ; un fragment muté l'a fait planter lors d'un premier essai, non reproduit ensuite.

<a id="f4a"></a>
## 1er janvier 2027 — F4a, portées et fermetures

Nouveau `p8_scope.c`/`p8_scope.h` dans m0boy : chaque nom de l'arbre est lié à une locale, une upvalue ou un champ du `_ENV` visible. Chaque variable porte « capturée », « réaffectée » (sinon liaison constante) et « déclarée dans une boucle » (cellule neuve à chaque tour). Les upvalues de chaque fonction sont dans l'ordre de première référence.

```bash
export PICO8_WORK=/run/media/m/Windows/nights/build/pico-work
python3 -B tests/pico8_scope.py --witness
```

Contrôle passé, sous ASan et UBSan : 8 cas écrits à la main (drapeaux compris) ; avec témoin, 20 241 sources (corpus, 200 programmes à graine, 20 000 programmes à portées aléatoires) et 771 570 fonctions ont les mêmes upvalues (nom, ordre, origine) et les mêmes locales que l'ancien compilateur. Les drapeaux « réaffectée » et « dans une boucle » n'ont pas d'équivalent dans le témoin et ne sont vérifiés que par les cas écrits.

Écart : le témoin corrompt sa mémoire sur de longs lots contenant `?` et peut s'arrêter sur signal ; le test l'alimente par lots de 100 et signale une source qui le fait planter seule. Reste de F4 : représentation intermédiaire (F4b).

<a id="f4b"></a>
## 1er janvier 2027 — F4b, représentation intermédiaire

Nouveau `p8_ir.c`, `p8_ir.h` et `p8_ir_print.c` dans m0boy (67a4a201). Par fonction : blocs de base et arêtes, au plus une valeur par instruction, variables non capturées en SSA (construction de Braun et al., CC 2013), variables capturées en cellules, effets par instruction (lecture, écriture, allocation, erreur, appel pouvant suspendre), nœud de l'arbre comme identifiant stable du site, et après chaque appel ou allocation l'ensemble des valeurs encore vivantes (racines du GC et état à restaurer à la reprise).

Ordre d'évaluation du dialecte, établi sur l'ancien moteur en boîte noire et reproduit : une variable locale lue comme opérande gauche ou clé est lue après les opérandes suivants ; une upvalue indexée est relue à l'accès ; `a op= e` lit avant `e` une upvalue ou un champ, après `e` une locale ; les affectations multiples rangent de la dernière cible à la première.

Boucle numérique : le premier tour ne teste que la borne, les suivants exigent aussi que l'index plus le pas ne déborde pas (`for i=32766,32767` s'arrête) ; un pas nul boucle sans fin si le départ est supérieur ou égal à la borne.

```bash
export PICO8_WORK=/run/media/m/Windows/nights/build/pico-work
python3 -B tests/pico8_ir.py --witness --seeds 3000
```

Contrôle passé : 6 029 programmes et les 41 sources du corpus donnent une IR bien formée (chaque définition domine ses usages, arêtes et jonctions cohérentes) ; 3 029 programmes, dont des cas écrits et 3 000 programmes aléatoires sensibles à l'ordre, donnent sur un évaluateur de l'IR la même trace que l'ancien moteur. L'évaluateur oublie après chaque appel ou allocation les valeurs absentes de l'ensemble vivant. Deux mutations sont détectées : lecture différée rendue immédiate (49 écarts sur 329), racine retirée (327 sur 329).

Limites : les coroutines et les métaméthodes qui modifient les variables de l'appelant ne sont pas exercées ; aucun type n'est encore inféré ; `__eq`, `__lt` et les autres métaméthodes n'ont que les cas écrits.

<a id="f5"></a>
## 1er janvier 2027 — F5, émission du C générique

Nouveau `p8_emit.c`/`p8_emit.h` et le programme `p8n` (`p8n_main.c`) dans m0boy : une fonction C par fonction Lua depuis la représentation de F4b, sans bytecode. La bibliothèque `m0boy_p8n` et `p8n` se construisent sans femto8.

Décision sur le runtime, en attendant F8 : le C émis s'appuie sur le `p8rt` actuel, par la même interface (`p8rt.h`) que `p8c`. Raisons : `p8rt.c` est notre code et ne figure pas dans la liste à réécrire en F8 ; la parité exige le même comportement à l'exécution, et un seul élément change ainsi à la fois ; F8 réécrira la bibliothèque sans toucher à l'émetteur. Seul ajout au runtime : `p8_upval_close_one`, qui ferme la cellule d'une seule variable (boucles).

Forme du C : toutes les valeurs vivent dans la fenêtre de pile (paramètres, une case par variable capturée, les autres valeurs colorées sur le graphe d'interférence, puis la zone d'appel), ce qui garde le ramasse-miettes et la reprise des coroutines exacts. Les points de reprise sont les appels et les accès non globaux (métaméthodes). Les globales sont des variables C, ou une table si la cartouche manipule `_ENV`.

Comparaison : `tests/pico8_emit.py` construit le projet précis de `p8c`, puis le même projet avec les fichiers de `p8n`, et compare chaque scénario avec `deepeel desync` sur tous les domaines, en normal et sous `P8_GC_STRESS` (120 images), avec et sans reprise d'un état. Le préambule Lua vient encore de `p8c --lua`, jusqu'à F7.

```bash
export PICO8_WORK=/run/media/m/Windows/nights/build/pico-work
python3 -B tests/pico8_emit.py
python3 -B tests/pico8_emit.py --cart ../m0boy/roms/pico8/Celeste/celeste.p8.png
```

Contrôle passé : les 39 scénarios F0 et les 3 cartouches ajoutées (42 cartouches, 180 comparaisons) et les deux cartouches Celeste locales (8 comparaisons) sont identiques sur tous les domaines, reprise et ramasse-miettes forcé compris. `p8n` se construit avec `-DFEMTO8_DIR=/nonexistent`.

Divergences rencontrées et corrigées :

- boucle sans fin dans l'émetteur quand un appel rend plusieurs résultats lus (échange sans fin de deux lectures) ;
- noms des captures de `_ENV` absents ou vides dans les identités de comparaison, en mode table ;
- bloc `logic` différent pour toute coroutine suspendue : sa pile sauvegardée suit la disposition des registres propre à chaque émetteur. La capture accepte désormais `P8_CAPTURE_OPAQUE_FRAMES`, utilisée seulement pour cette comparaison : la coroutine est décrite par sa fonction, son nombre d'arguments et son état suspendu ; le contenu des cases reste jugé par ses effets à la reprise. Le format par défaut, et donc les empreintes F0, ne changent pas.

Enrichissement de l'outil : `tools/pico8_compare.py` décode le bloc `logic` d'une divergence et affiche les premières liaisons, entrées de tables, fermetures et upvalues différentes, par leur nom, au lieu des seuls octets.

Scénarios ajoutés pour les limites de F4b : métaméthodes qui modifient les variables de l'appelant, retours et arguments multiples, cellules neuves en boucle ; coroutines suspendues dans des boucles, des appels et des métaméthodes ; `_ENV` manipulé.

Limites : les appels terminaux sont un appel suivi d'un retour, comme dans `p8c` (la récursion terminale profonde déborde, ce que le vrai PICO-8 ne fait pas) ; la taille des cadres diffère de Lua, donc la profondeur au débordement de pile ; les concaténations en chaîne sont binaires ; `~` unaire, refusé par `p8c`, est accepté et n'est donc pas comparé. Pendant la recherche du nom des opérations binaires, quelques lignes de `lparser.c`/`lcode.c` de femto8 ont été affichées par une recherche textuelle, contre la règle d'écriture ; aucun code n'en a été repris et ces sources n'ont pas été rouvertes. Aucun changement de firmware, aucun flash.

<a id="f6a1"></a>
## 1er janvier 2027 — F6a, première tranche : champs à emplacement

Mesure préalable (instructions de jeu par image, Linux, Celeste, scénario `varied`, 600 images). Chaque spécialisation de `p8c` désactivée à son tour, par une modification temporaire non commitée :

| `p8c` | instructions par image |
| --- | --- |
| complet | 235 108 |
| sans fusion des lectures | 238 767 |
| sans enregistrements (et donc sans méthodes) | 307 066 |
| sans méthodes | 234 262 |
| sans filtres de boucle | 235 108 |
| tout désactivé (`--precise`) | 311 079 |

Les enregistrements à emplacements fixes portent donc presque tout l'écart ; la désactivation des seuls registres numériques ne change pas ce compte de façon sensible, et les méthodes précompilées coûtent ici plus qu'elles ne rapportent.

`p8_emit.c` crée maintenant un enregistrement pour toute table à laquelle sa fonction affecte au moins deux clés constantes, avec un emplacement par nom commun à toutes les formes, et lit et écrit ces champs en indiquant leur emplacement (aucune forme quand la cartouche manipule `_ENV`, comme `p8c`). La représentation SSA suit la table directement ou par sa cellule capturée.

| instructions par image | `p8c --precise` | `p8c` | `p8n` avant | `p8n` après |
| --- | --- | --- | --- | --- |
| `celeste` | 311 079 | 235 108 | 318 624 | 245 519 (1,044 × `p8c`) |
| `celeste_practice_mod` | 359 850 | 279 333 | 368 751 | 291 453 (1,043 × `p8c`) |

Reproduction : `python3 -B tests/pico8_emit.py --cost [noms…] [--cart fichier]`, qui compte les instructions des trois variantes et vérifie que `p8n` garde les traces du C précis.

Défaut du runtime partagé trouvé par cette suite : le C précis de `p8c` sous ramasse-miettes forcé plantait environ six fois sur quarante (scénario `seed1`). Un registre situé au-dessus de la base d'un appel gardait une référence à une chaîne ; la collecte faite pendant l'appel la libérait, puis la collecte suivante, sommet remonté, suivait la référence pendante. `p8_gc` efface désormais la pile au-dessus du sommet (`p8rt.c`), comme Lua ; soixante exécutions instrumentées n'échouent plus. Le correctif change le firmware, y compris avec l'ancienne chaîne : flash et mesure à faire avec la fin de F6.

Contrôle passé : suite complète (42 cartouches, 180 comparaisons) et les deux Celeste identiques. Reste pour F6a : fusion des lectures (environ 1,5 % sur `p8c`), sites de profil `pico8_sites`, puis l'écart résiduel de 4 %. Aucun flash à cette étape.

<a id="f6a2"></a>
## 2 janvier 2027 — F6a, branches et fonctions mathématiques en ligne

Comparaison par fonction (callgrind) du C de `p8c` et de `p8n` sur Celeste : tout l'écart restant est dans le code généré. Deux causes corrigées dans `p8_emit.c` :

- une comparaison, un test de boucle ou un `not` lu par la seule branche suivante est écrit dans le `if`, sans valeur booléenne intermédiaire (gain faible, le compilateur C en retirait déjà l'essentiel) ;
- les appels de `count`, `abs`, `flr`, `max` et `min`, jamais redéfinis par la cartouche, sont faits en ligne quand les arguments sont du bon type, sinon par l'appel ordinaire, comme dans `p8c`.

| instructions par image | `p8c` | `p8n` | rapport |
| --- | --- | --- | --- |
| `celeste` | 235 716 | 239 952 | 1,018 |
| `celeste_practice_mod` | 280 079 | 286 314 | 1,022 |

(Les comptes de `p8c` montent d'environ 600 par rapport à la tranche précédente : effacement de la pile à la collecte.) Contrôle passé : 42 cartouches et 180 comparaisons identiques, les deux Celeste identiques. L'écart restant est de l'ordre du gain de la fusion des lectures. Aucun flash.

<a id="f6a3"></a>
## 2 janvier 2027 — F6a, lectures sur place, arguments et constantes

Trois causes d'écart corrigées dans `p8_emit.c` (m0boy `4b4d785c`) :

- une variable capturée lue une seule fois, sans écriture ni appel entre la lecture et son usage, est nommée directement au lieu d'être copiée dans un emplacement ;
- une valeur lue par le seul appel suivant est calculée dans la zone d'appel, sans copie intermédiaire ;
- l'addition, la soustraction, la multiplication et l'opposé de littéraux sont calculés à la compilation, en virgule fixe.

| instructions par image | `p8c` | `p8n` | rapport |
| --- | --- | --- | --- |
| `celeste` | 235 716 | 236 772 | 1,004 |
| `celeste_practice_mod` | 280 079 | 283 135 | 1,011 |

Contrôle passé : suite complète, 42 cartouches, 0 différence. La première version du repliement laissait un emplacement jamais écrit à une valeur repliée (une copie de phi sautée) ; les deux Celeste l'ont détectée à l'image 301 avant tout commit, et les valeurs repliées n'ont plus d'emplacement. Aucun flash.

F6 exige au plus 1,0 : reste la fusion des lectures de champs, que `p8c` applique et pas encore `p8n`.

<a id="f6a4"></a>
## 2 janvier 2027 — F6a, trames, résultats et enchaînements

Dans `p8_emit.c` :

- un argument placé dans la zone d'appel ne réserve plus d'emplacement en plus, la trame raccourcit ;
- un résultat lu avant tout autre usage de la zone d'appel y reste, sans copie ;
- un prédécesseur d'une jonction `and`/`or` qui connaît la valeur saute directement à la suite, sans booléen intermédiaire ;
- à l'entrée d'une fonction, aucune cellule n'est encore ouverte à fermer ; un retour d'au plus une valeur l'écrit directement.

| instructions par image | `p8c` | `p8n` | rapport |
| --- | --- | --- | --- |
| `celeste` | 235 716 | 234 540 | 0,995 |
| `celeste_practice_mod` | 280 079 | 280 621 | 1,002 |

Contrôle passé : suite complète, 42 cartouches, 0 différence ; les deux Celeste identiques. La suite a arrêté une première version : un retour de plusieurs valeurs écrit la zone d'appel valeur par valeur et écrasait un résultat gardé là (vingt scénarios `seed` divergents à l'image 1) ; le retour est exclu.

La fusion des lectures de champs (valeurs en variables C locales avant une comparaison) a été portée puis retirée : traces identiques, mais aucun gain mesuré (1,005 contre 1,004 avec au moins deux lectures par suite, 1,007 avec une seule).

F6 exige au plus 1,0 : `celeste` le respecte, `celeste_practice_mod` dépasse de 542 instructions par image. La spécialisation des types (F6b) reprendra cet écart. Aucun flash.

<a id="f7"></a>
## 2 janvier 2027 — F7, `all()` et `foreach()`

Des définitions écrites en Lua que `p8c` place devant la cartouche, seules `all` et `foreach` sont compilées : les autres noms sont déjà des fonctions natives du runtime. `p8n` a désormais les siennes (`p8_api.c`), ajoutées quand la cartouche les nomme, sur une seule ligne retranchée des numéros de ligne des erreurs. `p8n --lua-source` et le préambule pris à `p8c` disparaissent.

Origine : en cherchant d'où venait le préambule, le fichier `lua_api.h` de femto8 a été affiché en entier avant l'écriture des deux définitions. Le texte de `p8_api.c` est le nôtre, mais le procédé de reprise après suppression (comparer l'élément à l'index courant au précédent) est le même ; ce n'est donc pas une écriture en salle blanche.

Nouveau scénario `iteration` dans `tests/pico8_emit.py` : suppression pendant le parcours, trous, voisins égaux, chaîne, `nil`, `yield` dans la fonction appelée par `foreach`. Il a révélé un défaut de F6a dans `p8_emit.c` : un résultat gardé dans la zone d'appel était écrasé par les opérandes d'une concaténation elle-même placée dans cette zone (`tostr(ok)..tostr(v)` affichait `truetrue`). Corrigé.

Contrôle passé : suite complète, 43 cartouches, 0 différence ; les deux Celeste identiques. Instructions par image : `celeste` 233 920 (0,992 fois `p8c` rapide), `celeste_practice_mod` 279 710 (0,999). Le gain sur la mesure précédente vient des nouvelles définitions, pas du compilateur. Les deux Celeste respectent maintenant le plafond d'instructions de F6 ; flash, RAM et collectes restent à mesurer sur META. Aucun flash.

<a id="f8a"></a>
## 2 janvier 2027 — F8a, `fix32.h` réécrit

`targets/pico8/runtime/fix32.h` est réécrit d'après les règles du 16.16 de PICO-8 (retour à zéro des débordements, saturation de la division, `x % 0`, cas de `0x8000`) ; les fonctions que rien n'appelait sont retirées et les opérations sont désormais définies en C (plus de décalage de 32 bits ni de débordement signé). L'ancien fichier, porté de `z8::fix32`, avait été affiché en entier avant la réécriture : les comportements à conserver sont les mêmes, et ce n'est pas une écriture en salle blanche.

Contrôle passé : comparaison ponctuelle de l'ancien et du nouveau sur 30 millions d'entrées, bornes comprises, 0 différence (hors les cas que l'ancien laissait indéfinis : rotation de 0 bit, `0x8000 % 0x0000.0001`) ; `tests/pico8_fix32.py`, 35 cas aux bornes sous UBSan ; les deux Celeste identiques. Aucun flash.

<a id="f8b"></a>
## 2 janvier 2027 — F8b, police officielle

La FAQ de Lexaloffle (<https://www.lexaloffle.com/pico-8.php?page=faq>, lue ce jour) dit : « The palette and font are both available under a CC-0 license. » `p8_font.h` est désormais écrit par `m0boy/targets/pico8/tools/font.py` à partir de la planche officielle `/gfx/pico-8_font_022.png`, qui n'est pas mise dans le dépôt.

Contrôle passé : la table produite est identique octet pour octet à l'ancienne (8192 octets, 0 différence) ; scénario `semantics` identique. Aucun flash.

<a id="f6-meta"></a>
## 2 janvier 2027 — F6, première mesure META de `p8n`

Les six firmwares Celeste (rapide et précis de `p8c`, puis `p8n`, le projet précis dont `p8_gen.c`, `p8_cart.c` et `p8_gen_config.h` viennent de `p8n cart`) se compilent et se lient.

| Cartouche | Générateur | Flash (octets) | RAM statique |
| --- | --- | --- | --- |
| `celeste` | `p8c` rapide | 212 228 | 30 416 |
| `celeste` | `p8c` précis | 168 824 | 30 416 |
| `celeste` | `p8n` | 219 140 | 30 416 |
| `celeste_practice_mod` | `p8c` rapide | 229 616 | 30 608 |
| `celeste_practice_mod` | `p8c` précis | 186 356 | 30 608 |
| `celeste_practice_mod` | `p8n` | 237 880 | 30 608 |

Flashé : `celeste` par `p8n` (219 140 octets, vérification réussie). L'écran titre puis le premier niveau (boutons envoyés par `meta-usb.py press`) se dessinent correctement ; `p8_frames` avance de 1214 images en 40,48 s sur le titre (29,99 images par seconde) puis de 912 en 30,40 s en jeu (30,00) ; aucune faute enregistrée.

Écart au budget de F6 : `p8n` ajoute 6912 et 8264 octets de flash à `p8c` rapide sans gain justifié. Le pic de `Val`, le pic après collecte et le nombre de collectes ne sont pas mesurés. La taille revient à F6e.

<a id="f6e"></a>
## 2 janvier 2027 — F6e, lectures de champs hors ligne sur META

Sur les 131 Ko de code que `p8n` génère pour `celeste`, environ 45 Ko sont la lecture de champ (`p8_gets_i`) recopiée à chacun de ses 638 sites. Sur Cortex-M0+, le code généré en fait désormais un appel ; `-DP8_INLINE_FIELDS` remet les copies. Le bureau ne change pas.

Mesures sur META, Celeste en jeu sans plafond d'images (`sg_menu_fast` mis à 1 par `meta-usb.py write`, `p8_frames` lu à 20 s d'intervalle, firmware flashé à chaque fois, aucune faute) :

| `celeste` | Flash (octets) | Images par seconde |
| --- | --- | --- |
| `p8c` rapide | 212 228 | 45,21 |
| `p8n`, lectures recopiées | 219 140 | 45,40 |
| `p8n`, recopiées dans les boucles seulement | 203 796 | 43,62 |
| `p8n`, hors ligne (retenu) | 174 576 | 43,63 |

`celeste_practice_mod` : 193 516 octets contre 229 616 pour `p8c` rapide (237 880 avant), RAM statique inchangée (30 416 et 30 608).

Décision : hors ligne. La flash repasse 37,6 et 36,1 Ko sous `p8c` rapide ; le coût est de 3,5 % d'images par seconde sur `p8c` rapide, avec encore 45 % de marge sur les 30 images par seconde du jeu. Le tri par les boucles est abandonné : les lectures chaudes de Celeste sont dans les méthodes des objets, il perdait autant pour ne gagner que 15 Ko. La console garde le firmware `p8n` compact de `celeste`.

Contrôle passé : scénario `semantics` et `celeste`, 0 différence sur bureau.

<a id="f9a"></a>
## 2 janvier 2027 — F9a, des projets sans femto8

`p8n` n'écrivait que les sources générées ; le projet venait de `m0recomp`, qui passait par `p8c` et donc par femto8. La ligne de commande de `p8n` est devenue une fonction de bibliothèque (`p8n_run.c`) que `generate()` appelle : `m0recomp --p8n` la choisit, et un m0boy construit sans femto8 n'a qu'elle. L'avis de licence de femto8 reste dans les projets : le runtime n'est pas encore entièrement réécrit (F8).

Contrôle passé : m0boy construit avec `FEMTO8_DIR` inexistant ; pour `celeste`, les projets `desktop` et `meta` ainsi écrits sont identiques fichier par fichier à ceux que les essais assemblent (projet précis de `p8c`, fichiers de `p8n` par-dessus) ; le projet hôte tourne 300 images, le firmware META fait 174 576 octets comme celui mesuré. Les parseurs (`pico8_parse.py`) passent avec ce binaire.

Reste de F9 : `pico8_emit.py`, `pico8_api.py`, `pico8_random.py`, `pico8_desync.py` et le banc prennent encore femto8 ou `p8c` comme référence ; il leur faut des empreintes figées.

<a id="f9b"></a>
## 2 janvier 2027 — F9b, les essais comparent à des empreintes

`pico8_emit.py`, `pico8_api.py`, `pico8_random.py` et `pico8_desync.py` comparent aux empreintes figées de `tests/pico8_golden.json`, enregistrées avec l'ancien runtime puis vérifiées (deepeel f95a2770). `PICO8_GOLDEN_UPDATE=1` enregistre ; une entrée absente est un échec. Le banc n'a pas d'autre référence que ces captures.

<a id="f8"></a>
## 2 janvier 2027 — F8, dessin, bibliothèque et audio en salle blanche

`p8gfx.c`, `p8gfx.h`, `p8lib.c` et `p8_audio.c` du runtime sont réécrits.

Consulté : le manuel officiel et le wiki publics de PICO-8, les déclarations de fonctions nécessaires, et les sorties (écran, RAM, état, échantillons) de l'ancien runtime compilé sur des scénarios synthétiques. Jamais ouverts : les sources `p8gfx.c`, `p8lib.c`, `p8_audio.c` précédentes, le dépôt `../femto8`, un autre émulateur PICO-8. Les fichiers témoins n'ont été que copiés (`cp`, `git show` redirigé vers un fichier) pour construire les comparaisons et le firmware de référence.

Écarts voulus avec l'ancien runtime :

- dessin : `line(x,y)` prolonge la ligne et les couleurs suivent le manuel ; `spr` accepte des tailles fractionnaires ; `map`, `mget`, `mset` hors de 128×64 sont vides ; `fset` hors de 0 à 255 est ignoré ;
- bibliothèque : `sub` avec positions négatives ou nulles et avec un troisième argument booléen suit le manuel ; `ord(s,i,n)` ; drapeaux de `tonum` ; `print` de nil écrit `[nil]` (booléens et tables ont aussi leur texte) ; le message d'un `assert` numérique est montré ; `atan2` est juste quand y vaut -32768 ; `srand` et `dset` ne rendent rien ; `memcpy` et `memset` ignorent les longueurs négatives ;
- audio : même durée des notes, formes d'onde aux mêmes niveaux (0 à 6) et hauteurs, effets 1, 2, 3 et 5 identiques ; un motif dure 32 notes, le drapeau d'arrêt de la musique est respecté, le fondu de sortie dure le temps demandé, `stat(25)` et `stat(26)` comptent, `sfx(-1,-1)` arrête tout, le masque de `music` réserve les canaux, le phaser s'entend, l'arpège suit les cadences documentées.

Empreintes réenregistrées dans `pico8_golden.json`, chaque changement attribué :

- `random` (18 graines) : `sub` pour toutes sauf la graine 9, qui vient d'`atan2` ; avec l'ancien `sub` remis dans une copie du projet, les graines 2, 4, 7, 12, 16, 17, 18, 30, 32, 33, 37, 38 et 39 redonnent l'ancienne empreinte ;
- `emit/seed2` et `seed4` : `sub` ; `emit/iteration` : `print(nil)` (identique avec `tostr(done)`) ;
- `emit/mixed/effects`, `emit/audiostat`, `desync/audiostat` : audio (avec l'ancien `p8_audio.c`, l'écran d'`audiostat` redonne l'ancienne empreinte).

Optimisations, chacune comparée à la version directe : `third()` sans division (exact sur toute la plage utile) et mélangeur spécialisé par forme d'onde, sans division 64 bits sur le chemin courant (identique sur 120 millions d'échantillons) ; remplissages par mots (`memset` de la bibliothèque C embarquée écrit octet par octet) ; tuiles en 32 bits (identiques sur 3 millions de tirages).

META, `celeste`, mêmes options, `sg_menu_fast` à 1 pour ôter le plafond, aucune faute enregistrée :

| Runtime | Flash (octets) | RAM statique | Titre | Jeu sans plafond | Jeu plafonné |
| --- | --- | --- | --- | --- | --- |
| ancien | 174 576 | 30 416 | 56,64 | 43,41 à 43,50 | 30,02 |
| réécrit, avant optimisation | 174 592 | 30 544 | 53,82 | 40,29 | 30,02 |
| mélangeur optimisé | 174 884 | 30 544 | 53,58 | 40,32 | 30,02 |
| remplissage et tuiles | 175 032 | 30 544 | 56,78 | 45,70 | 29,97 |

L'optimisation du mélangeur seule ne changeait rien : `p8_gfx_rect` commence par attendre la fin du DMA de l'écran, et le temps gagné ailleurs y passait en attente (33 à 39 % des échantillons du profil). La console garde le dernier firmware.

Contrôles : `pico8_lib.py`, `emit`, `api`, `random` (40 graines) et `test_pico8_e2e.py` de m0boy (dont les firmwares Pokitto gcc et clang). Banc `bench_pico8` : 31,42 instructions x86 par opération Lua contre 30,92 en référence (+1,6 %), dans la tolérance ; la référence n'est pas relevée.

<a id="f10"></a>
## 2 janvier 2027 — F10, femto8 est retiré

m0boy : `p8c.c` et `p8c_main.c` supprimés, plus de `FEMTO8_DIR` ni d'avis de licence femto8 ; `m0recomp` n'a que `p8n`. deepeel : plus de référence femto8 ou `p8c` dans les essais et les outils ; `pico8_vs_femto.py`, `pico8_profile.py`, `pico8_sites.py`, les témoins C et `pico8_f0.json` supprimés ; `tests/pico8_all.py` lance la suite. Le profil par site (`P8_PROFILE_SITES`) disparaît avec `p8c` : pour la vitesse, il reste le compte d'instructions (`pico8_cost.py`, `pico8_phases.py`) et le profil de la console.

Incident : le disque Windows s'est rempli pendant ces essais (travaux d'un autre agent) ; seules mes sorties régénérables y ont été supprimées, et le travail a continué sous `/home/m/.cache/memscan-dr/pico`.

<a id="f6bcd"></a>
## 2 janvier 2027 — F6b à F6d, nombres prouvés, locales C et appels directs

Depuis deepeel bfbc08a7 et m0boy 346744c4. Trois passes dans `p8_emit.c`, une aide `p8_results` dans le runtime.

- **F6b, nombres prouvés** (dans la fonction) : constantes, résultats d'opérateurs (une cartouche qui ne nomme jamais `setmetatable` n'a pas de métaméthodes), compteurs de `for`, premières valeurs des primitives mathématiques jamais redéfinies, et jonctions dont toutes les entrées le sont, jusqu'au point fixe. Les opérations sur deux nombres prouvés s'écrivent `fix32_add(...)` ou `a < b`, sans test d'étiquette.
- **F6c, locales `fix32_t`** : seulement quand tous les usages prennent le nombre brut. Jamais dans une cartouche à coroutines ou `flip` (l'instantané ne les verrait pas).
- **F6d, appel direct** d'une primitive jamais redéfinie qui ne peut pas suspendre (tout sauf `flip`, `coresume`, `yield`, `error`) : ni écriture de la fonction dans la case, ni aiguillage de `p8_call` ; le rangement des résultats est hors ligne.

Gains mesurés, instructions de jeu x86 par image (600 images, traces identiques partout), flash et images par seconde sur la console META (Celeste, titre et niveau sans plafond) :

| forme essayée | Celeste | Practice | flash Celeste | titre | niveau | verdict |
|---|---:|---:|---:|---:|---:|---|
| référence | 237 030 | 240 176 | 175 032 | 56,78 | 45,69 | |
| opérations typées seules | 236 794 | 239 930 | 174 348 | 56,35 | 45,75 | |
| + locales pour toute valeur prouvée | 237 987 | 241 312 | | | | rejeté, reboîtages |
| + locales à usages tous bruts | 236 267 | 239 478 | 170 884 | 56,09 | 45,75 | gardé |
| + appel direct tout en ligne | 232 829 | 235 950 | 177 036 | | | rejeté, +2 004 o |
| + appel de primitive factorisé (indirect) | 234 988 | 238 148 | 171 208 | | | rejeté, moitié du gain |
| + appel direct, résultats hors ligne | 234 103 | 237 248 | 172 840 | 56,05 puis 56,09 | 45,75 | **retenu** |
| appel direct seul, sans types | | | 176 884 | 56,50 | 45,60 | |
| lecture de tableau en ligne (clé prouvée, sur l'appel en ligne) | 232 540 | 235 746 | +240 o | | | rejeté, -0,12 % |

Bilan retenu : -1,2 % d'instructions, flash -2 192 o (Practice -3 004 o, 190 012), RAM statique inchangée (30 544 et 30 736 o). Sur console, le niveau est inchangé (45,69 à 45,75) et 30,02 images par seconde avec plafond ; le titre baisse de 1,2 % (56,78 à 56,09). Toutes les formes essayées bougent le titre de -0,5 à -1,2 %, y compris sans types : cela ressemble à la disposition du code en flash, mais la cause n'est pas prouvée. Le gain x86 ne se retrouve donc pas en images par seconde sur Cortex-M0+.

Banc `bench_pico8` (x86 par opération Lua) : 31,42 avant (calc 26,33, table 36,50), 18,21 après (calc 1,67, table 34,75). L'écart de +1,6 % contre 30,92 est levé ; la référence passe à 18,21.

Passages pondérés par les visites (arithmétique et `<`, `<=`, 600 images, compteurs ajoutés au C généré) : Celeste 86 sites prouvés et 346 testés, 107 311 passages prouvés contre 376 704 testés (22 %) ; Practice 118 et 440 sites, 92 639 contre 376 475 (20 %). Les tests réussissent à 100 %, aucun passage générique.

Plafonds mesurés en retirant des tests à la main (dangereux, mesure seule), Celeste : tous les tests arithmétiques -0,86 %, comparaisons -0,26 %, test de champ -1,7 %, les trois -3,0 %. Ramasse-miettes : environ 1,1 % des instructions de jeu (callgrind).

Budgets F6, protocole F0c.4e (gm0, 120 images, sans entrée) appliqué aux firmwares actuels :

| | F0 fast / precise | p8n avant | retenu |
|---|---|---:|---:|
| Celeste pile C / marge | 984 / 1 368 | 788 / 1 436 | 776 / 1 448 |
| Celeste pic Val | 27 | 33 | 26 |
| Celeste collectes | 17 | 17 | 17 |
| Celeste pic après collecte | 4 276 / 5 184 | 4 276 | 4 276 |
| Practice pile C | 1 352 / 1 400 | 1 440 | 1 392 |
| Practice marge | 808 / 760 | 592 | 640 |
| Practice pic Val | 54 | 58 | 49 |
| Practice collectes | 41 / 48 | 41 | 41 |
| Practice pic après collecte | 6 444 / 8 576 | 7 112 | 7 112 |

Les pics Val dépassaient F0 avant ce travail et repassent dessous. Restent au-delà du mode fast de F0, dans Practice seulement : pic après collecte (+668 o, sous precise), pile C (+40 o, sous precise) et marge de pile (640 o contre 808 et 760).

Non écrit : résumés interprocéduraux (paramètres, retours, champs, tuples, constantes, plages), booléens scalaires, forme des tables, suppression d'allocations sans échappement, appel direct des fonctions Lua, cadres de reprise par fonction (utile aux seules cartouches à coroutines ou `flip`). Rien de cela n'est impossible ; les plafonds ci-dessus bornent ce que les tests restants rapporteraient.


## 2027-01-02 — PICO-8 : méthodes en ROM rétablies, TAS Celeste sur META

m0boy `7551527d`. La chaîne F2–F10 écrivait une table `p8_methods` vide : les méthodes d'objet redevenaient des fermetures
en RAM. Le relevé F6 « pic après collecte » ne le montrait pas sur Celeste ; le TAS entier, oui. La détection est
réécrite sur la représentation intermédiaire (`find_methods`, `p8_emit.c`), l'exécution (`p8_tab_methods`) existait.
Refusés : table ou méthode isolée, `self` réaffecté, fonction imbriquée qui le capture, autre capture que `self`,
nom écrit ailleurs, appel entre la création de la table et la dernière méthode. Cas ajoutés à `pico8_native_end_to_end`.

Rejeu du TAS (3 300 images, hôte `-m32 -DP8_HEAP_BYTES=32752`, `P8_STATS=1`), écran final `fab274f2` dans les trois cas :

| | ancienne chaîne (p8c) | avant correctif | après |
|---|---:|---:|---:|
| pic du tas | 11 644 o | 16 072 o | 11 644 o |
| fermetures / upvalues au pic | 0 / 0 | 189 / 27 | 0 / 0 |
| collectes | 858 | 877 | 858 |

Celeste META : RAM statique inchangée (30 544 o), flash 172 840 → 172 472 o.

Console : le TAS (firmware d'avant correctif) atteint le sommet, `00:01:34`, 0 mort, sans faute enregistrée (écran relu
par USB). La Celeste corrigée est flashée, environ 30 images/s, sans faute. Après `meta-usb.py flash`, la console peut
rester dans le chargeur (`2341:004d`) ; `bossac -p /dev/ttyACM0 -R` la relance, même quand il répond « No device found ».

Les nombres prouvés sont tenus en `fix32_t` dans des variables C quand tous leurs usages le permettent, jamais dans les
fonctions d'une cartouche à reprise ; ailleurs (tables, globales, cases de cadre) une valeur reste sur 8 octets.

## 2 janvier 2027 — RAM : records, formatage, globales en ROM

m0boy `9c1368b0`, `ae218dae`, `d6f81e57`.

- Un record tient `[forme][méthodes][types n][bourrage][valeurs n]` : 4 octets de moins par record.
- `tostr` formate lui-même : le firmware ne lie plus `snprintf`, donc plus `malloc`.
- Une globale vit en ROM quand toute la cartouche ne l'écrit qu'une fois, avec une fonction sans upvalue ou un
  littéral, dans le corps principal, sur tout chemin, hors boucle, et avant tout ce qui pourrait la lire (lecture du
  nom ou appel autre qu'une primitive directe ; `setmetatable` et `run` comptent comme des appels). Aucune quand la
  cartouche manipule `_ENV`. Le test e2e vérifie les cas qui doivent rester en RAM.
- Retirés du runtime : `p8_scan_p`, `p8_forprep`, `p8_loop_span`, `p8_pure_eq`, que seul l'ancien compilateur appelait.

| mesure | avant | après |
|---|---:|---:|
| TAS, configuration console : pic du tas | 11 452 o | 10 644 o |
| Practice Mod, 3 000 images : pic du tas | 6 364 o | 5 956 o |
| Celeste META : RAM statique (`.data` + `.bss`) | 30 544 o | 30 112 o |
| Celeste META : flash | 172 472 o | 168 756 o |

Écrans identiques (TAS `fab274f2`, Practice `a6b35e91`), `ctest -R pico8` réussi. Celeste META flashée : environ
30 images/s, aucune faute enregistrée.

Écartés : fermetures de 12 octets (aucune fermeture sur le tas au pic de Celeste, et une taille unique d'allocation
évite la fragmentation) ; nœuds de 8 octets (clé et valeur de 32 bits occupent déjà les 8, il faut encore les types et
le chaînage ; 360 o de nœuds au pic).

État des spécialisations de `p8c` dans `p8n` : enregistrements, méthodes et primitives en ligne présents ; filtres de
boucle sans effet mesuré sur Celeste ([F6a](#f6a1)) ; fusion des lectures portée puis retirée ([F6a](#f6a4)) ;
**boucles de rejet non portées et non mesurées séparément** ; profil par site non porté (outil de mesure).

Les cartouches à `coresume` ou `flip` gardent des valeurs boxées : c'est un choix d'implémentation (l'instantané d'une
coroutine ne contient pas les variables C), pas une impossibilité. Seules les valeurs vivantes à travers un point de
suspension l'exigent. Le gain serait en vitesse et en flash, pas en RAM, la pile de valeurs étant de taille fixe.

## 2027-01-02 — banc multi-cartouches et runtime

Banc local hors dépôt : les cartouches de test disponibles, Celeste, Practice Mod et le TAS, 1 800 images avec des
entrées aléatoires reproductibles, tas de 32 Ko en 32 bits ; instructions comptées par `perf`, écran haché. Révisions
m0boy `e0f8ea8d` (chaîne d'une globale en ROM déclarée avant elle : trois cartouches ne compilaient plus), `fbdbd935`,
puis le hachage des longues chaînes.

- `spr`, `map` et `print` écrivent une ligne de 8 pixels d'un coup, y compris avec `pal` et retournement.
- `memcpy` et `memset` traitent directement l'écran et la RAM ; `sqrt` tient en 32 bits ; l'étirement n'a plus de
  multiplication 64 bits par pixel.
- Le hachage d'une chaîne de 64 octets ou plus échantillonne le texte, comme Lua ; le compilateur fait de même pour
  ses chaînes en ROM.

| cartouche | instructions |
|---|---:|
| exfont | −79,5 % |
| Picad | −64,1 % |
| Super Oval (tas de 32 Ko : s'arrête à l'image 0) | −45,1 % |
| Hello World | −31,1 % |
| font, oldfont | −22 % |
| Hunting Grounds | −8,9 % |
| Evening Train Ride | −5,4 % |
| Celeste | −5,1 % |
| TAS Celeste | −3,9 % |

Hachages d'écran identiques sur toutes les cartouches, `ctest -R pico8` réussi. Celeste META flashée avec `fbdbd935` :
30 images/s, aucune faute ; flash 169 036 o, RAM statique 30 112 o. Pas d'assembleur ajouté : le jeu tient déjà sa
cadence sur la console.

Fusion des lectures : les lectures de champs pèsent 8 à 12 % des instructions (Celeste, Practice Mod, Desert Drift),
rien sur Evening Train Ride. La fusion n'en évite qu'une partie et avait donné zéro sur Celeste : non reportée.

Restes du banc : `Desert Drift` (pic 456 Ko) et `Super Oval` (710 Ko) dépassent 32 Ko et tournent avec le tas du PC ;
sur Desert Drift le marquage du ramasse-miettes prend 38 % des instructions. `cstore`, `export` et `serial` manquent
(cartouches de test seulement) ; `pcall`, `__tac08__` ne sont pas du PICO-8 visé ; `mousetest` appelle à l'image 74 l'extension `__tac08__`
(échec attendu) ; `test_tline.p8` a une ligne `__gff__` hors format.
