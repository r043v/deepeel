# Mega Drive : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : budget par bloc (P7), Z80 encore interprété.
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : moyenne : DMA et H-int natifs possibles ; Z80 et YM sur leur fil.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| Mega Drive (68000) | 23 | 273 | 669 | son (64 %), puis 68000 |

## Constats

Les numéros renvoient aux deux audits d'origine.

### P7. 68000 : reste une échéance par instruction, registres en mémoire

- Où : code émis (`recompiler/src/cpu/m68k/emitter.cpp`), `md_full_cpu.c:92` à `:100`.
- Mesuré : 23 instructions par instruction, dont environ 14 dans la région et le reste dans `md_full_step_native`,
  `run_slice` et la boucle de trame.
- Constaté dans le code émis depuis la ROM : `SR` en locale et drapeaux différés (acquis du jour), mais `fc_ +=` puis
  `if (M68K_OVER)` après **chaque** instruction, `D`/`A` lus et écrits dans `m->`. Aucune garde `memcmp` ici : le coût de
  garde cité par l'audit précédent (M1) ne concerne pas le code en ROM de la Mega Drive.
- Faire : une échéance par bloc droit (sortie précise en repli), registres en locales entre deux accès au bus.
- Gain estimé : 23 → 15 à 17 ; profite à la Mega Drive, à la Neo Geo et au son Saturn. Risque : moyen (date des IRQ).
  Effort : M à G. Vérifier : `tests/m68k_forms.py`, `tests/test_megadrive_e2e.py`, films.

### M1. 68000 (résumé seulement)

Émetteur partagé par la Mega Drive, la Neo Geo et la Saturn : un travail profite aux trois. Constats déjà établis :
garde `memcmp` par instruction et test d'échéance après chaque instruction (`cpu/m68k/emitter.cpp:704`, `:731`, `:757`),
16,7 instructions hôte par instruction dans le code généré. Direction : garde par région invalidée à l'écriture, temps
par bloc, échéance aux têtes de boucle (audit Saturn, T10). Travail en cours ailleurs : non approfondi.

### Z1. Mega Drive : Z80 interprété, diagnostics dans le binaire du jeu

- Où : `targets/megadrive/runtime/md_full_audio.c:196` et `:202` (`getenv` et table `DP_MD_ZADJ` par instruction du
  chemin lent), `:230` (`z80_save` teste un drapeau de journal à chaque écriture), `:242` à `:269` (`z80_run`). Le
  fichier est copié tel quel dans les projets générés (`system/megadrive/generator.cpp:166`). `getenv` apparaît aussi
  33 fois dans ce fichier, 13 dans `md_full_bus.c`, 9 dans `md_full_cpu.c`.
- Coût : faible sur le chemin rapide (variables statiques) ; non mesuré.
- Faire : compiler les diagnostics et les modes « comme Gens » hors des projets générés (un seul `M0_DIAG`). Puis
  essayer la traduction du pilote Z80 avec `z80_chain_emit.h` : le code est en RAM, donc gardé par formes observées en
  couverture et invalidé à l'écriture.
- Gain estimé : quelques pour cent pour le nettoyage ; la traduction, 3 à 8 % du total à confirmer (l'audio FM domine).
- Risque : moyen pour la traduction (timing de `/INT` et du bus). Effort : P, puis G.
- Vérifier : PCM et état identiques, films Sonic.
