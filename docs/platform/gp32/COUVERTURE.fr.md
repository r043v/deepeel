# GP32 : exploration et couverture

Norme commune : [COUVERTURE](../../COUVERTURE.fr.md).

## Surfaces matérielles (norme §3)

Le pont m0boy (`targets/gp32/runtime`, ARM920T + S3C2400X01) sur le noyau
générique. Particularités : couverture indexée sur une image prise en SDRAM
après démarrage, états paginés (1 Kio adressé par contenu), ARM et Thumb,
fourches d'IRQ sur les 32 sources, sessions allégées. Pas de film TAS : les
techniques TAS sont sans objet, remplacées par les sessions aléatoires et le
statique. Détail et limites : [GP32.fr.md](README.fr.md).
