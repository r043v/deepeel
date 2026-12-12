# Couverture guidée par les variables d’index

Document de reprise à mettre à jour avec les changements et les mesures.
Lire aussi GB.fr.md et COUVERTURE.fr.md. Les ROM réelles restent hors dépôt.
Les campagnes de comparaison utilisent DEEPEEL_NO_TAS=1 et des sorties neuves.

## Invariants

Une borne décrit une valeur rencontrée. Elle ne prouve ni la continuité du
domaine ni la validité d’un pointeur. Seule une lecture du jeu sur le circuit
normal peut valider une piste. Les sondes ne publient ni état, ni couverture,
ni origine de copie. Les clés de code et de données sont des index ROM compacts.
Les fenêtres de recherche sont bornées et les saturations signalées.

## Étapes et contexte de reprise

1. [x] Conserver les trous réguliers H dans les index de snapshots. Le premier
   essai a montré des candidats réels mais aucun gain causal établi.
2. [x] Apprendre les domaines par site de lecture RAM, cellule physique et
   lecteur ROM. Garder les valeurs distinctes et les bornes naturelles.
3. [x] Rejouer les valeurs intermédiaires dans une fenêtre isolée, vérifier le
   calcul réel et suivre les lectures suivantes (pointeurs et ressources).
4. [x] Publier des cibles séparées et guider les essais manette. Réévaluer
   les cibles après fusion des observations et limiter les essais à vide.
5. [x] Vérifier sur fixture et trajets contrôlés, consigner les limites. La comparaison de rendement en campagne reste ouverte.
6. [ ] Étendre l’analyse aux contraintes de contrôle, aux producteurs de RAM,
   aux décompresseurs longs et à la recherche de séquences de boutons.

## Désassemblage

Le noyau décode déjà les instructions visitées via DpIsa. Utiliser ce flux
pour construire les relations utiles avant le rendu du listing. Le rendu
complet reste en fin de campagne dans src/deepeel.c. Une interprétation
linéaire initiale de toutes les banques mélangerait code, tables et données.
Ne jamais utiliser une hypothèse de désassemblage comme preuve d’exécution.

## Implémentation au 12 décembre 2026

- `src/explore/core_observe.c` et `index_domain.h` suivent le dernier octet lu
  en RAM de travail puis la première lecture ROM sous 16 instructions.
  La clé associe les sites ROM du chargement et du lecteur, l’adresse CPU
  et la cellule RAM physique. Les 256 valeurs possibles ont deux ensembles
  distincts, valeurs naturelles et valeurs déjà essayées. L’association
  temporelle peut manquer une dépendance si une autre lecture RAM intervient.
- `index_probe.h` attend une nouvelle visite du chargement après deux valeurs
  différentes et une variation de l’adresse ROM. Le worker sauvegarde cet
  état et attend le résultat d’un clone sur un fil séparé. Le clone rejoue
  le cas témoin puis recharge le même état avant chaque modification. Le
  lecteur doit lire une adresse différente. Le premier octet encore inconnu
  et absent de la trace témoin est proposé, y compris après un déréférencement.
  Le clone n’a pas les observateurs qui remplissent la couverture du noyau.
  Les événements éventuels du recompileur portent le marqueur suspect.
- Le premier prototype rechargeait l’état dans la machine principale. Sur
  Super Mario Land et Mystic Quest, la sérialisation après restauration
  pouvait différer. Cette approche a été retirée. Ne jamais la réintroduire
  comme solution de repli quand aucun clone n’est disponible.
- `core.c` active les sondes pour les sessions aléatoires observées à un
  worker avec `--snap-diverse`, index de snapshots et suivi des lectures.
  Il faut une plage de RAM déclarée, un clone indépendant, et des opérations
  de sauvegarde, chargement, observation et écriture. Si le clone ne peut
  pas être obtenu, le jeu continue sans sondes. La campagne utilise un seul
  worker interne par processus et désactive `--ram-mutate`. Une session
  fabriquée ne doit pas exporter de snapshot de progression.
- La fenêtre d’une sonde est de 128 pas et 32 lectures ROM au maximum.
  Une session garde 1 024 sites et 1 024 pistes. La limite de 512 essais
  disparaît avec `--unbounded`. Le journal `index domains` donne les essais,
  rejets, pistes, collisions et saturations. Une piste peut être écartée
  avant publication, notamment si le jeu a depuis atteint la cible.
- Dans `snapshot-index/*.access`, le format est
  `I cible lecteur chargement adresse cellule min max valeur rang boutons suspect`.
  Les cinq premiers nombres et les boutons sont hexadécimaux. Le rang
  vaut zéro pour la lecture directe. Les autres nombres sont décimaux.
  Les bornes sont locales à la session. Les index ne restaurent aucune RAM.
- `auto.c` relit ces pistes, vérifie la couverture fusionnée et conserve le
  quota et les pénalités du secteur. Pour une relecture aléatoire ciblée,
  `--index-pad` reprend brièvement une combinaison déjà observée pendant
  une variation dans le sens souhaité. Cette corrélation ne garantit pas
  que la manette contrôle la variable.

## Prochaine reprise

Comparer à budget CPU identique les octets naturels nouveaux sur plusieurs
graines, avec et sans sondes. Distinguer une cible retrouvée par un autre
worker d’une cible atteinte par la relecture associée. Ne pas déduire un
gain du nombre de pistes. Puis traiter l’étape 6. Le suivi actuel ne
reconstitue ni les expressions complètes des registres, ni les domaines de
plusieurs variables couplées. Il ne prouve pas une décompression complète.

## Contrôles de cette passe

La fixture GB `fix_index_domain` alterne 20 et 24. Le test
`core_index_domain` exige les trois pistes 21, 22, 23 et compare les fichiers
de couverture et les états avec ceux du même trajet sans sonde.

Comparaison Linux sur 4 200 trames par ROM, une graine, sans TAS, en mode
`explore --jobs 1 --observe --random 1 --random-walk --ram-mutate 0`,
avec index de snapshots, puis avec `--no-index-replay`. Dans les deux cas
`coverage.bin` et tous les snapshots sont identiques octet par octet.

| ROM | Sites | Essais | Cibles distinctes publiées |
| --- | ---: | ---: | ---: |
| Super Mario Land (World) | 90 | 202 | 21 |
| Mystic Quest (France) | 128 | 512 | 389 |

Mystic Quest a atteint la limite d’essais. Les rejets du journal incluent
également les témoins qui ne retrouvent pas le lecteur. Ces observations
vérifient l’isolation sur les trajets testés, pas le rendement des campagnes.

Suite Linux finale, 229 tests réussis, un test optionnel ignoré (lr_gambatte_parity).

## Recherche des divergences de chemin
- [x] Marquer toutes les pistes suspectes, élargir les pas de table et
  comparer les chemins après le lecteur dans le clone commun.
- [x] Vérifier la divergence et l’isolation des sondes.

Le noyau compare les suites d’index ROM des instructions du témoin et de
l’essai. Les deux traces doivent atteindre le lecteur au même pas et y lire
des adresses différentes. Après ce lecteur, seule la première divergence
est retenue, si les deux PC sont en ROM et si la nouvelle adresse est
absente de toute la trace témoin et des observations locales. Une ligne
`J` reprend les champs de `I`, avec pour rang le nombre de pas entre la
sortie du lecteur et la divergence (zéro dès l’instruction suivante).
Ce signal couvre aussi les sauts indirects. Il ne prouve ni la cause de la
divergence ni la possibilité d’atteindre cet état avec la manette.

Les lignes `H`, `I` et `J` portent le suffixe `suspect`. Les anciens formats
restent lus comme suspects. Ces hypothèses partagent les mécanismes de
priorité, de quota et de retrait après observation. Elles ne modifient
ni les drapeaux de la carte ni le désassemblage. Les pas de table vont
de 1 à 15 octets car les quatre intervalles doivent tenir dans 64 octets.

La fixture compare la valeur lue à 3. Seul l’index 22 déclenche le saut
vers $0180. Le test exige cette unique cible J et les trois lectures I.
Au premier essai sur Mystic Quest, les J partageaient 512 places avec
les I et le nombre de cibles I distinctes est passé de 389 à 213.
Le tampon peut désormais contenir deux propositions par essai borné
(une lecture et une divergence). Le budget de calcul reste à 512 essais.

Le suivi d’origine utilise 32 bits jusqu’au classement des chemins. Le bit
16 des options BIOS était tronqué en mémoire. Sur disque, la position du
bit reste codée sur cinq bits, sans changement de format. Les anciennes
origines déjà perdues ne sont pas récupérables.

### Contrôle après séparation des pistes

Même protocole sur 4 200 trames sans TAS. Les ensembles d’adresses I sont
identiques à ceux de la première passe, vérification adresse par adresse.
Les fichiers de couverture et les états sont identiques avec et sans
sondes. Toutes les lignes de piste portent le suffixe `suspect`.

| ROM | H distinctes | I distinctes | J distinctes |
| --- | ---: | ---: | ---: |
| Super Mario Land (World) | 5 | 21 | 5 |
| Mystic Quest (France) | 49 | 389 | 297 |

Les ensembles peuvent se recouper. Le plafond de 512 essais est toujours
atteint sur Mystic Quest. La prochaine mesure doit porter sur les gains
naturels après relecture en campagne, à budget comparable.

### Scouts natifs et stagnation

Sur Super Mario Land 2, 18 rapports de scouts identiques malgré des
palettes différentes. Deux essais isolés de trois secondes avec la même
graine et 120 puis 1 800 trames entre états ont aussi produit les mêmes
16 adresses. Une palette différente ne prouve aucune progression. Le
superviseur mesure le gain à la fusion du rapport et cesse les relances
au premier passage sans nouveau code. Voir GB-HISTORIQUE.fr.md.
