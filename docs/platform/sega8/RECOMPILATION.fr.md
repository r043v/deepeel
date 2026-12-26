# Master System, Game Gear et SG-1000 : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : rien de structurel.
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : moyenne : IRQ de ligne et VBlank ; banques à résoudre à la traduction.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| SG-1000 (Z80) | 8,6 | 70 | 657 | vidéo |
| Master System (Z80) | 11 | 69 | 277 | VDP (81 %, remplissage pixel par pixel écran éteint) |

## Constats

Les numéros renvoient aux deux audits d'origine.

### Z2. Cinq lectures du Z80 à maintenir

- Où : `cpu/z80/decoder.cpp` et `z80.c`, `targets/sg1000/runtime/z80_fast.h` (GG, SG-1000, NGP, Mega Drive),
  `system/sg1000/emitter.cpp` (traducteur complet), `z80_chain_emit.h` (Neo Geo).
- Coût : maintenance ; les gains (drapeaux, attentes) d'un traducteur ne profitent pas à l'autre.
- Faire : un seul émetteur Z80 paramétré (accès mémoire, ports, échéance, garde) tiré de `system/sg1000`, qui remplace
  la chaîne Neo Geo et sert au Z80 sonore de la Mega Drive.
- Gain estimé : indirect. Risque : moyen. Effort : G.
