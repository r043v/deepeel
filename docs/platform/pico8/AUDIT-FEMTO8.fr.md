# PICO-8 — Audit du passage au C natif, 1er janvier 2027

**Décision recommandée.** Conserver les deux émissions. Remplacer le frontal rend la construction indépendante. Pour alléger le jeu il faut surtout changer la représentation des valeurs, des appels et des tables dans le C émis. F0 doit commencer par réparer la mesure. [Plan révisé](PLAN-REMPLACEMENT-FEMTO8.fr.md) et [reproduction](JOURNAL.fr.md#audit-f0).

## Ce que paie le jeu

Dans m0boy b2fb1cfe, `recompiler/CMakeLists.txt:181-201` lie le lecteur et Lua modifié à l'outil hôte. Dans `recompiler/src/system/pico8/`, `generator.cpp:88-99` appelle p8c en processus, `p8c.c:1462-1499` décode, préfixe l'API, appelle `luaL_loadbuffer` et parcourt les Proto. Le bytecode sert d'entrée au générateur. Le jeu contient déjà des fonctions C, des branches et un runtime maison. Même le mode précis compile en C. Supprimer le compilateur Lua hôte ne récupère donc pas sa taille sur META.

| Mécanisme actuel dans p8c.c | Ce qu'il évite | Coût résiduel ou limite |
|---|---|---|
| `global_of`, `has_global_slot`, `needs_env_table`, `note_name` | Résolution de noms constants, sélection de primitives et ressources | Une table d'environnement peut désactiver méthodes, formes, fusions et intégration de primitives pour toute la cartouche. Tester aussi les noms construits à l'exécution. |
| `build_source:1348` | Omet les définitions natives ou jugées inutilisées | Recherche textuelle, 32 définitions, huit passes. Une chaîne calculée peut cacher un usage. Prévoir un catalogue, une fermeture transitive et la conservation des noms observables via l'environnement. |
| `number_flow:302`, `transfer:273` | Point fixe intrafonction, intersection aux jonctions, constantes, copies, calculs et boucles numériques | Un bit « sûrement nombre » par registre. Paramètres inconnus, captures exclues partout, lectures de champs, globales, upvalues et résultats d'appels sans preuve propagée. Aucun suivi de l'identité d'une variable entre réutilisations du registre. |
| `both:1118`, `emit_raw` | Calcul fixe direct pour +, −, ×, /, modulo, AND, OR, XOR et comparaisons prouvées | Les résultats arithmétiques réécrivent encore le tag dans R. Le transfert connaît davantage d'opérateurs que cette émission directe. Un nombre prouvé ne garantit pas une locale C brute. |
| `live_flow:635`, `emit_fused:767`, `skip_loop:842`, `loop_filter:576` | Temporaires, lectures et parcours spécialisés sur motifs, écritures mortes évitées | Dépendent de séquences et cibles de sauts du bytecode. Les chemins gardés gardent du C générique. Une fusion peut dupliquer les points de comptage. |
| `find_method_sets:431`, `find_shapes:490`, `place_shapes:525` | Évite certaines fermetures et recherches de clés constantes, champs à emplacement | Recensement local après NEWTABLE, jusqu'à 255 formes. Dans `p8rt.c:297,426,622`, les enregistrements ont encore valeurs, types, marquage et correction des références. Une forme ne prouve ni le type ni la présence du champ. |
| `inline_native:1022`, OP_CALL | `count`, `abs`, `flr`, `max`, `min` à arité reconnue avec garde et un résultat | Sinon `p8_call`, y compris retours multiples et appels dynamiques. Un changement de cible ou de métatable peut invalider une hypothèse. |
| `emit_suspend`, `resumable:1495` | Évite le protocole de reprise quand inutile | Décision large à la lecture de flip ou coresume. Distinguer à terme les fonctions qui peuvent suspendre, y compris via callbacks et métaméthodes. |

Dans `targets/pico8/runtime/p8rt.h:44-59`, la signature commune reçoit une base de Val, une arité et une fermeture. Val contient une union et un tag 32 bits. Pile de valeurs, upvalues ouvertes, tables, allocations et GC restent nécessaires aux opérations dynamiques. Le GC peut déplacer des données. Une référence C conservée au-delà d'un appel demande une garantie de stabilité ou un rechargement. Le précis partage le runtime, le frontal et une partie des choix de globales avec le spécialisé. Une erreur commune peut passer la comparaison.

## Mesure neuve sur Celeste

Même entrée locale, GCC 16.2.1, Linux x86-64, objet isolé de p8_gen.c, sans édition de liens. Les deux sorties annoncent 94 fonctions, 110 globales et 75 chaînes.

| Mesure | Précis | Spécialisé |
|---|---:|---:|
| GNU size, text (octets) | 127 281 | 189 212 |
| data | 2 576 | 4 784 |
| bss | 1 376 | 1 376 |
| Occurrences C de p8_call | 375 | 375 |
| Occurrences C de p8_add_p / sub_p / mul_p / div_p | 177 / 64 / 52 / 28 | 172 / 63 / 39 / 25 |
| Opérations annoncées sur nombres connus | 0 | 60 |

**+48,7 % de text** sur cet objet. Les chemins de secours existent dans le source même s'ils ne s'exécutent jamais. Ces comptes ne donnent ni taux de spécialisation dynamique, ni durée, ni taille du firmware. Comparer les cartes de liaison par cible avant de retenir un dédoublement. Le [journal](JOURNAL.fr.md) rapporte historiquement 7,1 fois moins d'instructions hôte face à femto8 sur le scénario modifié de 3 300 images, et dans un autre profil de 600 images 19 % pour le dessin des sprites, 9 % pour p8_gets_p et moins de 2 % pour p8_call. Ces mesures antérieures ne comparent pas les deux émissions actuelles. Ne pas confondre ce scénario avec les 3 010 images de la clôture META.

## Obstacles à F0, par priorité

État initial avant correction. Les points 1 et 2 ont été traités en [F0a](JOURNAL.fr.md#f0a).

1. **Compteur doublé, reproduit.** `emit_proto` écrit vers /dev/null à la ligne 1488 puis vers le C à la ligne 1606. Les trois incréments de specialized_ops comptent les deux passes. Une addition directe donne 2 pour un seul site. Sur Celeste on retrouve 30 lignes directes des familles concernées. Compter uniquement l'émission finale, par site et catégorie. Réinitialiser le contexte entre conversions et tester deux conversions dans le même processus.
2. **Profil spécialisé inutilisable sur ce cas, reproduit.** `tools/pico8_capture.py:21-33` exige des identifiants contigus une seule fois dans le texte et au plus un helper par intervalle. `emit_fused:820` réémet des visites. Sur Celeste, generic_paths accepte le précis et rejette le spécialisé. Même sans rejet, p8_hits ne dit pas si une garde a échoué. Émettre le manifeste des sites depuis le compilateur, compter au point de branchement et distinguer visites logiques, succès, repli et motif. Tester fusion réussie, échec en milieu de fusion et boucle sautée. Vérifier la conservation des comptes sans doubler une visite.
3. **État comparable à définir avant F1.** Dans `tools/pico8/capture.c:39-48,140-162`, seuls entrées, écran, palettes, RNG et fréquence sont communs. PCM, logic et gc_roots sont natifs. `logic.h:89-130` parcourt les globales dans l'ordre de sauvegarde et numérote les fonctions par prototype. Changer le préambule ou l'ordre d'émission peut fausser le diagnostic. Définir racines nommées, identités lexicales stables, graphe avec alias, cycles, métatables et captures, ordre d'itération observable, état suspendu et persistance. Vérifier ce qui manque par reprise et comparaison des images suivantes. Séparer diagnostic GC et égalité sémantique. Versionner le format et conserver un décodeur F0.
4. **Banc et tests couplés au bytecode.** `tests/bench_platforms.py:1914` divise par 3 ou 4 opcodes supposés. Passer aux instructions par itération utile et par image, recalibrer avant retrait. `tools/pico8_capture.py:49-66` reconstruit les prototypes depuis le C. Migrer aussi pico8_sites, pico8_roots et leurs fixtures. Interdire un succès par disparition des tests sous `if(TARGET p8c)` ou par saut du test PC.
5. **Périmètre du retrait.** En plus de F10, vérifier dans deepeel les deux CMakeLists, baseline, bench, capture.c, logic.h et scripts de test. Dans m0boy vérifier recompiler/CMakeLists, system.cpp, generator.cpp, test_pc_target.py, test_pico8_e2e.py, AGENTS, README et documentation. Auditer aussi p8main, p8rt, p8_audio.h, constantes et données générées. Une mention ne prouve pas une dérivation. Documenter pour chaque élément sa provenance et son remplacement. Maintenir les avis tant que du contenu concerné est livré.

## Essais discriminants pour le futur compilateur

| Programme synthétique | Résultat à vérifier dans le C et à l'exécution |
|---|---|
| Accumulateur local numérique, appel pur de même type, boucle imbriquée | Chemin chaud en fix32_t sans Val temporaire, lecture de tag ni appel dynamique. Tester débordement, fractions négatives et bornes de boucle. |
| Même nom masqué, jonction nombre ou nil, puis chaîne, faux et zéro | Types par définition, jonction prudente, vérité Lua et conversions inchangées. |
| Champ numérique via deux alias puis suppression, clé calculée ou __index | Invalidation ou garde avant lecture, un seul effet observable même après échec de garde. |
| Fonction redéfinie, méthode remplacée, _ENV calculé, fermeture qui modifie une capture | Cible directe uniquement si prouvée ou vérifiée, lecture à jour après appel. |
| Table locale puis variantes retournée, capturée, utilisée comme clé, publiée ou suspendue | Élimination seulement si identité et durée de vie le permettent. Tester GC forcé et sauvegarde pendant suspension. |
| Appels multiples, varargs, récursion terminale, yield dans foreach, flip imbriqué | Arité, ordre des effets, pile bornée quand applicable et reprise exacte sans rejouer les effets. |
| Boucle avec mutation de tableau, trous et métaméthodes | Ordre et suppression observables conservés, invalidation des hypothèses de densité et de longueur. |

Publier pour chaque famille le C minimal attendu, le nombre de sites prouvés, gardés et génériques, les visites par branche, les octets et le coût par image. Une spécialisation absente doit avoir une raison consultable. Ne pas fixer de quota arbitraire de code natif.
