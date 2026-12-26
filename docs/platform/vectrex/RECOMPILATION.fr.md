# Vectrex : recompilation

État relevé le 26 décembre 2026 (m0boy `375496f`/`018d3be`). Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : retour (P3).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : très forte : l'image dépend du temps des écritures VIA ; rester fidèle.

## Mesure (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| Vectrex (6809) | 13 | 143 | 148 | |
