# Game Boy et Game Boy Color : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : rien de structurel ; mémoire en ligne (faible).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : forte : STAT, effets par ligne, code comptant les cycles, banques.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| Game Boy (SM83) | 9,1 | 84 | 114 | conversion d'image de l'hôte (57 %) |

## Constats

Les numéros renvoient aux deux audits d'origine.

### G1. Game Boy sur PC : le code généré est compilé en `-Os`

- Où : `recompiler/src/codegen/meta_emitter.cpp:2066` (`#pragma GCC optimize("Os")`),
  `targets/meta/runtime/gbl_profile.h:129` et `:223` (défaut à 1), `meta_emitter.cpp:2506` (la configuration PC ne le
  remet pas à 0). Les émetteurs NES, PCE, SNES et Vectrex limitent bien `-Os` à `__arm__`.
- Coût : non mesuré.
- Faire : `#define GBL_GEN_OPTIMIZE_SIZE 0` pour la cible PC (et AKA si la place le permet).
- Gain estimé : 0 à 20 % du code généré (souvent peu sur le total). Risque : faible. Effort : P (une ligne).
- Vérifier : même banc que `docs/PERFORMANCES.fr.md`, avec et sans PGO, empreintes identiques.

### G2. SM83 : registres globaux et mémoire derrière un appel

- Où : `targets/meta/runtime/gbl.h:39` (`gbl_cpu_t gbr`), `meta_emitter.cpp:1519` (`gbl_rd` émis),
  `targets/meta/runtime/gbl_core.c:2010` et `:2044` (`gbl_rd`, `gbl_wr` hors ligne, conflits DMA testés à chaque accès).
- Coût : non mesuré. Un appel opaque force le compilateur à relire et réécrire `gbr`. La disposition a été choisie pour
  Thumb (un accès à déplacement immédiat par registre).
- Faire : sur hôte, chemin rapide intégré (table de pages, un seul drapeau « DMA en cours ») et chemin lent `noinline,
  cold` ; ensuite seulement, essayer les registres en locales comme en NES. Ne pas toucher au chemin des firmwares sans
  mesure de taille.
- Gain estimé : 3 à 6 instructions hôte par instruction. Risque : faible. Effort : P (mémoire), M (locales).
- Vérifier : `meta_register_ir_semantics`, mode `--meta-precise`, empreintes.

### F1. Ancien chemin SM83 `desktop` (environ 7 000 lignes)

- Où : `recompiler/src/main.cpp:2290` (cible par défaut `desktop`), `:3631` (exige un runtime `gbrt` externe),
  `codegen/c_emitter.cpp` (5 211 lignes), `ir/ir_builder.cpp`, `ir/ir_optimizer.cpp:30` (`FlagElimination` vide),
  `generator.cpp`. Aucun `gbrt.h` dans le dépôt.
- Coût : code à compiler et à maintenir ; d'après la lecture, `m0recomp jeu.gb` sans `--target` échoue (**à confirmer**
  en l'exécutant). `m0boy` passe toujours `--target` (`build.cpp:545`).
- Faire : cible par défaut `pc`, puis supprimer le chemin après accord du propriétaire. Garder `analyzer.cpp`, qui sert
  à la couverture statique du chemin `meta`.
- Gain : aucun à l'exécution ; simplification forte. Risque : faible (usage externe de `--runtime-dir`). Effort : P à M.
