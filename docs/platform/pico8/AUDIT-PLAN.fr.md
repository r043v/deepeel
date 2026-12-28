# Audit du plan PICO-8 (28 décembre 2026, Claude)

Relecture de [PLAN.fr.md](PLAN.fr.md) et du code de `../m0boy` (copie de travail, P03 en cours), sans essai.
Le socle P01 à P03 est solide. Les manques ci-dessous sont intégrés au [plan](PLAN.fr.md) (contrôles communs, P03o, P05, P12) depuis le 28 décembre 2026. La correction du GC (dernière ligne) est commitée dans m0boy.

| Manque | Constat | Proposition |
|---|---|---|
| **Langage incomplet** | `p8c.c` écarte `cocreate`, `coresume`, `costatus`, `yield` et `pack` ; métatables, `cartdata`/`dget`/`dset`, `load`/`run`, `split`, `_G` et `_ENV` pris comme valeur sont absents (`docs/PICO8.fr.md`). P14 ne dit que « fonctions Lua manquantes par lots ». | Une étape **avant P05**, car elle change la représentation du programme : coroutines (cadres suspendables dans le C émis), métatables, `_ENV`. Recenser d'abord ce que le corpus de cartouches utilise. |
| **`flip()` sans effet** | `p8_natives.def` l'associe à `n_nop`. Une cartouche avec sa propre boucle et `flip()` ne rend rien ou ne rend pas la main. | Traiter avec les coroutines : point de suspension de trame. Test à boucle propre. |
| Repli pour ce qui ne se compile pas | Le plan garde la traduction directe comme oracle, pas un interpréteur. Une construction non traduite arrête la conversion. | Annoncer à la conversion, par cartouche, ce qui manque (P14), et écrire si femto8 sert de repli ou non. |
| Oracle indépendant | P02 compare à femto8, `audio` et `logic` seulement entre natifs. | Comparer le son à femto8 à fréquence égale, ou écrire pourquoi c'est impossible. |
| Essais aléatoires | Seulement des sources synthétiques choisies. Les autres plateformes ont des tests à graine. | Générateur de programmes Lua PICO-8 à graine enregistrée, natif contre femto8, dès P05. |
| Conventions | `CONVENTIONS-PLATEFORMES.fr.md` dit couverture, analyse statique et instruction invitée « sans objet », et le test natif « non exécuté, `p8c` absent ». | P01 l'exécute : corriger la ligne du tableau. |
| Mesure commune | Aucune entrée PICO-8 dans `tests/bench_platforms.py`. | Ajouter un banc (instructions hôte par image sur une cartouche synthétique), relevé à chaque étape. |
| Vidéo | Aucune étape Vulkan. | L'écran fait 128 × 128, dessiné au CPU : l'écrire comme justification, et afficher par le shader commun. |
| Licences | femto8 est sous MIT (Ben Baker) ; le plan s'appuie sur son lecteur et son compilateur. | Noter la licence et les avis à livrer avec un projet généré. |
| Travail non commité | La correction d'une racine GC oubliée (P03f) et les compteurs restent en diff local dans m0boy. | Commiter la correction du GC à part, avec son test, sans attendre la fin de P03. |
