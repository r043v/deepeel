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
boucle de 10 instructions avec RAM et JSR/RTS, hash d'état identique) donne 59,43 instructions hôte
par instruction invitée pour le code traduit et 831,68 pour l'interpréteur du même projet (relevé du
28 décembre, 80,16 / 1006,04 avant les changements ci-dessous ; 61,16 sans LTO contre 83,61 avant en
mesure directe sans LTO). Le
89 → 50 de `m0boy/docs/SNES.fr.md` provient d'un autre programme et d'un total d'hôte complet, pas de
ce banc ; voir `memscan/docs/CONVENTIONS-PLATEFORMES.fr.md`.

Le profil du banc montrait deux postes : le renvoi par le répartiteur entre régions à chaque JSR/RTS
(environ 38 instructions hôte par instruction invitée dans `snes_run`, `snes_native_window`,
`snes_gen_lookup` et les marges) et la division par 6 de `slow_` à chaque `SNES_FETCH` (environ 18
instructions par instruction). Depuis le 28 décembre, les appels `JSR`/`JSL` vers une région traduite
appellent directement la fonction C quand la marge de la région appelée tient dans celle de l'appelant,
avec reprise directe sur le site de retour si `SNES_RESUMED` confirme l'état (`RTS`/`RTL` revérifié au
site de retour, repli sinon) ; `SNES_FETCH_AT` utilise une table de quotient/reste par 6 pour la plage
bornée de `slow_` avec repli sur la division générale. Les 2 048 cas `snes_recompilation_total`, les
essais `snes_native_end_to_end` et `snes_port_end_to_end` restent la preuve de parité ; le hash du banc
reste identique à `--interp`.

Le 28 décembre (6502-1b, m0boy `ac5d8892`), la marge de fenêtre du mode rapide couvre désormais tout le
segment entre deux contrôles d'échéance (et non sa seule instruction la plus chère) et le spin `BRA *`
ne double plus sa récupération : les échéances 1..600, 2 000 000 et 20 000 000 cycles, le scénario
système audio SPC/DSP et les essais `snes_native_end_to_end` donnent les mêmes `cycles`, `run_hash`,
`image_hash`, `audio_hash` et WAV que `--interp`, sans filtrage ; le banc donne 59,44 / 831,68.
Détail, captures et limites dans [RECOMPILATION-6502](../RECOMPILATION-6502.fr.md).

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
