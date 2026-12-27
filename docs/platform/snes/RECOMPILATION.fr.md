# SNES : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : mémoire en ligne (P4), son (P5), repli très cher.
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : forte : HDMA, IRQ H/V, SPC700 et coprocesseurs sur leurs fils.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| SNES (65816) | environ 89 | environ 1000 | 4528 | SPC700/DSP (environ 60 %), accès mémoire du code traduit (P4) |

Ce tableau est le relevé historique du 26 décembre 2026 (audit de 600 trames, hôte complet). Avec le
code courant, le banc synthétique CPU-only de `memscan/tests/bench_platforms.py` (2 000 000 cycles,
boucle de 10 instructions avec RAM et JSR/RTS, hash d'état identique) donne 80,16 instructions hôte
par instruction invitée pour le code traduit et 1006,04 pour l'interpréteur du même projet. Le
89 → 50 de `m0boy/docs/SNES.fr.md` provient d'un autre programme et d'un total d'hôte complet, pas de
ce banc ; voir `memscan/docs/CONVENTIONS-PLATEFORMES.fr.md`.

## Constats

Les numéros renvoient aux deux audits d'origine.

### P4. SNES : chaque accès mémoire du code traduit passe par le bus complet

- Où : `targets/snes/runtime/snes_gen.h:56` à `:65` (`SNES_RD`/`SNES_WR`), `snes.c:765` (`snes_bus_read`) et `:868`
  (`snes_bus_write`, avec deux `getenv` de diagnostic sur la route de la WRAM, `:874` à `:889`).
- Mesuré : environ 89 instructions par instruction, dont environ 35 dans `snes_bus_read`/`write` (part relevée par
  échantillonnage) et 35 dans les régions elles-mêmes. Même une adresse constante (`$0010`) est appelée.
- Faire : page directe, pile et adresses constantes en WRAM écrites en ligne (`machine.wram`), avec le coût de vitesse
  constant ; `mdr` mis à jour ; sortir les diagnostics de la compilation des jeux.
- Gain estimé : 89 → 50 à 60. Risque : moyen (bus ouvert, SA-1, traces deepeel : garder le chemin lent sous ces options).
  Effort : P à M. Vérifier : `tests/test_snes_recomp.py`, `audio_hash` et `image_hash`.
- L'interpréteur SNES coûte environ 1000 instructions par instruction (`snes_interp` 36 %, bus, HDMA) : tout ce que la
  couverture ne traduit pas est très cher. À profiler séparément.
