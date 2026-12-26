# Game Boy Advance : exploration et couverture

Norme commune : [COUVERTURE](../../COUVERTURE.fr.md).

## Surfaces matérielles (norme §3)

Le runtime GBA de m0boy (ARM7TDMI, cœur ARMv4T commun avec la GP32) sur le noyau
générique. Clés = octet de la cartouche ; code en IWRAM et EWRAM rattaché à ses
octets source ; fourches d'IRQ ; carte de code avec les mots exécutés en RAM.
Images multiboot et films VBM ou BK2 (`--tas`) depuis 0.614.0. Les copies dont la
source est déjà en RAM sont suivies jusqu'aux octets de l'image.
