# Neo Geo MVS

deepeel utilise les deux CPU et le LSPC de m0boy. Le chargeur reconnaît
Top Hunter NGM-046 par les CRC de ses puces. Il prend le BIOS `neogeo.zip`
à côté du jeu, ou à l'emplacement donné par `--bios`. Les fichiers restent
hors du dépôt.

```sh
deepeel neogeo explore /chemin/tophuntr.zip --watch 60 --mapwin \
  --max-total 3000000 --cov output/neogeo/tophuntr.cov
deepeel neogeo explore /chemin/tophuntr.zip \
  --dsy-boot 3 output/neogeo/boot.dsy --dsy-events
```

L'exploration cible le 68000 par défaut et le Z80 avec `--cpu z80`. Les
deux CPU continuent de tourner et d'alimenter la couverture dans les deux cas.
Les lectures de C, S, SFIX et LO par le LSPC sont comptées comme accès vidéo.
La campagne générique `deepeel /chemin/tophuntr.zip --live-coverage` reconnaît
aussi la cartouche. Les options `--live-flags` et `--live-frame` fournissent les
fichiers aux outils de supervision.

Les captures DSY3 exposent la VRAM, les deux palettes, la palette active, les
latches et échéances du LSPC, les CPU, les RAM et l'image 320×224. Le domaine
`bus_digest` contient un compteur et un hachage par appareil et type
d'événement. Avec `--dsy-events`, `ng_events` ajoute les événements ordonnés
du modèle, y compris les listes de sprites, les lectures de motifs et de
palettes, l'animation et les IRQ. Chaque entrée de 28 octets contient le cycle
sur 64 bits, quatre octets de type, appareil, région et réserve, puis quatre
mots de 32 bits pour l'adresse, l'offset, la taille et la valeur, en petit-boutiste.

Le pilote optionnel `tools/neogeo_bizhawk.py` de `desync run` utilise
`DEEPEEL_BIZHAWK_291` pour retrouver BizHawk et TASVideos pour identifier le
film. Le recalage du film 9785S reste à faire.
