# Plan : synchronisation de NiGHTS et optimisation du cœur Saturn (2026-12-17)

Pour reprendre la recompilation, lire et mettre à jour le [plan de travail NiGHTS](AUDIT-OPTIMISATION-NIGHTS.fr.md).

**28 décembre 2026 : NiGHTS est en dernière priorité** (décision du propriétaire). Mesures et prochaine action :
[rejeu du 28 décembre](AUDIT-OPTIMISATION-NIGHTS.fr.md#rejeu-du-28-décembre-2026-et-mise-en-attente).

## Priorités du 20 décembre 2026

1. Terminer le duo TAS 3810M et attract, puis vérifier l’inférence de
   leur union. Voir [la lecture de la carte](README.fr.md#lire-la-couverture-en-direct).
2. Comparer les régions et le pas simple à révision identique sur
   1 500 puis 10 000 trames. Le [prototype](RECOMPILATION.fr.md) reste isolé.
3. Reprendre la [synchronisation du boss](SYNC.fr.md) autour de la trame
   8 800 avec Saturnus. La parité entre deux exécutions de m0boy ne suffit
   pas à établir la synchro du film.

## Point de départ (observations de l'outil, 0.597.0)

| État (`060ffc00`) | Référence | Candidat |
|---|---|---|
| 00 | 1496 | 1497 |
| 01 | 2011 | 2011 |
| 00 | 8208 | 8209 |
| 01 | 8513 | 8515 |
| 0d | 9784 | absent |
| 01 | 10148 | absent |
| 02 | 10163 | 10163 |
| 03 | 10340 | 10342 |
| 00 | 10834 | absent |

L'écart de chargement de 1495 est rattrapé à l'état de 2011 : il ne sert plus de fil conducteur.

## A. Synchronisation (dans l'ordre, un run à la fois)

1. **Voir ce qui manque.** Images référence et candidat de 9700 à 9850 et de 10750 à 10900 : qu'est-ce que
   l'état `0d` (pause, menu, fin de parcours) et à quoi ressemble le candidat au même moment ?
2. **Séparer décalage d'entrées et défaut de comportement.** Rejouer jusqu'à 11000 avec la manette décalée
   de -2 à +2 trames à partir de 8515 (`DP_TAS_PAD_SHIFT`, `_FROM`). Environ 4 minutes par run.
3. **Si un décalage rétablit 9784 puis 10834 :** compter les trames où le jeu lit la manette, des deux côtés,
   et trouver le premier chargement ou la première trame en retard qui les sépare.
4. **Sinon :** `deepeel desync` sur la WRAM de 8515 à 9784, en écartant les tampons `06002000` et `060e2000` ;
   chercher la première différence qui persiste (position, compteur, aléa), puis son écrivain
   (`REF_WATCHW` côté référence, trace `DEEPEEL_SAT_INSTR` côté candidat).
5. **Corriger :** dans m0boy si c'est un défaut de fidélité avéré, sinon dans le patch de compatibilité.

Fin : état `00@10834` atteint et niveau 2 vérifié à l'image.

Si la cause est une dérive de cycles : apparier par rang (jamais au plus proche), à travail égal. Restent
inexpliqués environ 1 000 cycles par intervalle autour de l'interruption de la boucle de chargement.

## B. Optimisation

1. **Banc dans le dépôt** : 3000 trames, temps et empreinte du DSY (identité exigée). Le script actuel est
   dans un dossier temporaire.
2. **Répartition du temps par composant** (`perf`, par symbole) : SH-2, VDP1/VDP2, 68k et SCSP, CD, DSP.
   Travailler le plus gros ; le chemin par instruction du SH-2 est déjà plat.
3. **PGO dans les binaires de release** (gain déjà mesuré : 15 % sur deepeel).
4. **Recompilation par blocs, prototype borné** : une seule boucle chaude (`06007000-06007300`), bloc
   produit à partir de la couverture, cycles comptés comme l'interpréteur. Généraliser seulement si
   l'empreinte est identique et le gain d'au moins 15 % sur le banc ; sinon abandonner et le consigner.

Pas de banc pendant qu'un autre run tourne. Commit et push à chaque résultat probant.
