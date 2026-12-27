# NES : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : échéance juste (P1), repli (P2), retour (P3).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : très forte : sprite 0, `$2002`, IRQ de mapper, temps par cycles.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| NES (6502) | 9,1 | 69 | 795 | conversion de l'hôte et PPU ; **dérive du temps** (P1) |

Ce tableau est le relevé historique du 26 décembre 2026 (audit de 600 trames). Le relevé actuel
sur fixture synthétique CPU-only, sans attente (`m0boy/tests/6502_bench.py nes`), donne 8,53
instructions hôte par instruction invitée pour le code traduit et 61,11 pour l'interpréteur du
même projet, hash d'état identique (voir `memscan/docs/CONVENTIONS-PLATEFORMES.fr.md`). Pour le
portage `--nes-port`, l'ancien −34,1 % (commit `a67f2104`, ancien émetteur NES) et le −75,2 %
actuel (traducteur 6502/HuC6280 commun, `7c56fd97`) sont expliqués dans
`m0boy/docs/platform/nes/RECOMPILATION.fr.md`.

## Constats

Les numéros renvoient aux deux audits d'origine.

### P1. NES : le code traduit fait tourner le processeur environ 10 % trop vite

- Où : `targets/nes/runtime/nes.c:241` (`cpu_until = nes->cpu.cycles + step`).
- Mesuré : sur 600 trames, 19 656 151 cycles en natif contre 18 309 973 en `--interp` ; la boucle d'attente donne
  17 920 807 dans les deux cas (la valeur attendue est d'environ 17,87 millions). Les empreintes diffèrent.
- Cause : le budget d'une ligne part du compteur courant, donc le dépassement n'est jamais repris. Le code traduit ne
  teste le budget qu'aux étiquettes (dépassement plus long), l'interpréteur après chaque instruction (environ 2,5 %).
- Faire : cumuler une échéance absolue (`line_until += step`) et la sauver dans l'état ; `pce.c:326` le fait déjà
  (`cpu_target`). Gain : temps juste, et environ 9 % d'instructions invitées exécutées en moins par trame.
- Risque : faible à moyen (empreintes et états sauvés à régénérer). Effort : P.
- Vérifier : cycles natifs égaux à ceux de `--interp` à une instruction près ; `tests/test_nes_e2e.py`.
- Les autres hôtes mesurés (SG, SMS, PCE, SNES, Vectrex) ne montrent pas cette dérive.

### P2. NES : le code non traduit coûte deux fois plus que l'interpréteur

- Où : `targets/nes/runtime/6502.c:535` à `:556` (recherche `nes_gen_lookup`, puis `nes6502_interp` pour **une** instruction).
- Mesuré : projet sans profil 133 instructions par instruction, contre 69 avec `--interp`. PC Engine sans profil : 74
  contre 73, pas de surcoût.
- Faire : dans ce cas, laisser l'interpréteur avancer jusqu'à un transfert de contrôle, et ne chercher une région qu'aux
  cibles de saut, d'appel et de retour. Gain : jusqu'à 133 → environ 75 sur le code manquant et le code en RAM.
- Risque : faible (les entrées au milieu d'un bloc doivent rester des cibles connues). Effort : P à M.
- Vérifier : même banc ; `run_hash` identique après P1.
