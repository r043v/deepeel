# Vectrex : exploration et recompilation

État relevé le 27 décembre 2026. Méthode, limites des mesures et chantiers communs :
[audit des recompilateurs](../../RECOMPILATION-AUDIT.fr.md). Les gains sont des estimations.

- Manque pour le [modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) : retour (P3).
- [Vrai portage](../../RECOMPILATION-PORTAGE.fr.md), difficulté propre : très forte : l'image dépend du temps des écritures VIA ; rester fidèle.

## Exploration dans deepeel

`deepeel vectrex explore CART.vec [--bios BIOS.vec] --cov CART.cov` ajoute la machine Vectrex
(6809 + 6522 VIA + AY-3-8912) au noyau commun. Le BIOS de 4 ou 8 Kio est facultatif (pris aussi à côté de la cartouche ;
sans lui, voir [couverture](COUVERTURE.fr.md)). `regs vectrex` expose le registre de 16 entrées VIA (dont les
minuteries et l'IRQ VIA) ; les lectures et écritures de données du CPU sont vues par les
observateurs du noyau (`on_read`/`on_write`), les prélèvements d'opcodes ne le sont pas. Le
registre de périphériques est celui du profil, les régions sont la cartouche `0000-7fff`,
la RAM `c800-cbff`, la VIA `d000-d00f` et la ROM système `e000-ffff`.

La couverture sort au format commun :

```text
# deepeel vectrex coverage v1 (generic kernel): bank offset flags(...) hits
00 000e 21 1
...
```

Les têtes de la cartouche sont indexées par leur décalage dans le fichier ; celles du BIOS
gardent leur adresse CPU `e000-ffff`. Un projet recompilé avec `M0_COVERAGE=FICHIER` signale
en v1 les têtes qu'il a dû interpréter, avec leur `# rom` ; `m0recomp --coverage` relit ce
fichier ou l'ancien profil texte du hôte.

## Mesure (instructions hôte par instruction invitée)

Relevé du 27 décembre 2026 sur fixture synthétique (aucun jeu), `perf stat -e
instructions:u`, 600 trames. La fixture est une boucle de 11 instructions / 47 cycles avec
lecture-écriture en RAM, appel et retour ; le nombre d'instructions invitées (~4,21 M) est
déduit des cycles affichés. Le coût de la même boucle d'attente IFR (sautée par la VIA) est
retranché du total natif et du total interpréteur pour exclure l'attente et la trame hôte.
Observations d'outil, pas mesures matérielles.

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| Vectrex (6809) | 11,1 | 145,1 | 141,7 | aucune ventilation par poste sur cette fixture |

Le projet traduit compile les régions 6809 (`src/vx_gen.c`), la boucle d'attente VIA étant
sautée par le détecteur de spin ; le même binaire avec `--interp` sert d'oracle.
