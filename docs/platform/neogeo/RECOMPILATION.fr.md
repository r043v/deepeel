# Neo Geo MVS : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : budget par bloc (P7).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : la plus faible du lot : peu d'effets par ligne, sprites à présenter à la trame.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| Neo Geo | non mesuré | non mesuré | | aucune fixture ; même émetteur 68000 que la Mega Drive |

## Constats

Les numéros renvoient aux deux audits d'origine.

### M1. 68000 (résumé seulement)

Émetteur partagé par la Mega Drive, la Neo Geo et la Saturn : un travail profite aux trois. Constats déjà établis :
garde `memcmp` par instruction et test d'échéance après chaque instruction (`cpu/m68k/emitter.cpp:704`, `:731`, `:757`),
16,7 instructions hôte par instruction dans le code généré. Direction : garde par région invalidée à l'écriture, temps
par bloc, échéance aux têtes de boucle (audit Saturn, T10). Travail en cours ailleurs : non approfondi.

L'hôte recompilé `neogeo_host` imprime un `state_hash` (FNV-1a de l'état de la carte, du 68000 et
du Z80 son) ; `tests/test_ng_port.py` et `cov_loop_neogeo` le comparent à `--interp`.
