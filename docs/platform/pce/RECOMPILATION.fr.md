# PC Engine : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : retour (P3).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : forte : IRQ raster fréquentes.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| PC Engine (HuC6280) | 15 | 73 | 314 | aiguilleur au retour (P3) |
