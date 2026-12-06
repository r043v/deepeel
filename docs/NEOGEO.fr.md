# Neo Geo MVS

Voir le [diagnostic de synchronisation et la livraison native](NEOGEO-SYNC.fr.md).

deepeel utilise les deux CPU et le LSPC de m0boy. Le chargeur est générique :
les puces d'un set MVS sont reconnues par leur suffixe MAME (`p1`, `sp2`… pour
P avec entrelacement de mots de 16 bits, `mN`, `sN`, `cN` par paires
entrelacées, `vN`), les tailles de régions suivent la cartouche. Le chip
sécurité vient du zip BIOS (`neogeo.zip` à côté du jeu, ou `--bios`), choisi
par CRC d'après le nom court MAME du BIOS (`--bios-entry` ne sert que de
repli par nom de membre) ; la table couvre le `NEOGEO_BIOS` de MAME 0.252,
la version que BizHawk 2.9.1 pilote. Le zip BIOS fournit aussi `sm1`, `sfix`
et `lo`. Un film BK2 sans clé `[<driver>] bios` dans ses SyncSettings démarre
sur le BIOS par défaut du driver MAME (`euro`). Les fichiers restent hors du
dépôt.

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
`lspc_pending` contient les écritures VRAM en attente de la fin du cycle bus.
Le domaine
`bus_digest` contient un compteur et un hachage par appareil et type
d'événement. Avec `--dsy-events`, `ng_events` ajoute les événements ordonnés
du modèle, y compris les listes de sprites, les lectures de motifs et de
palettes, l'animation et les IRQ. Chaque entrée de 28 octets contient le cycle
sur 64 bits, quatre octets de type, appareil, région et réserve, puis quatre
mots de 32 bits pour l'adresse, l'offset, la taille et la valeur, en petit-boutiste.

Le pilote optionnel `tools/neogeo_bizhawk.py` de `desync run` utilise
`DEEPEEL_BIZHAWK_291` pour retrouver BizHawk et TASVideos pour identifier le
film. Le profil de démarrage `--boot-profile` du film 9785S charge l’état
capturé à la sortie du BIOS MVS US v2 à la trame 560. La ROM du BIOS reste
utilisée pour ses appels ultérieurs. Le profil s’obtient avec
`tools/neogeo_boot_profile.py` à partir de la capture de référence.

La campagne de couverture peut utiliser ce même profil pour rejouer le TAS.
Utiliser un nouveau dossier de sortie pour repartir avec des points de reprise
issus de ce rejeu.

```sh
deepeel /chemin/tophuntr.zip --live-coverage --movie-id 9785S \
  --boot-profile /chemin/9785S-boot-v2.ngb --out output/neogeo/live-9785S-hle
```

La couverture suit aussi les lectures des ROM V par les décodeurs ADPCM.
Le domaine DSY3 `ym2610_adpcm` expose les positions, accumulateurs, flags de
fin et la phase des décodeurs de m0boy. Avec `--dsy-events`, le domaine
`bz_mmio` de BizHawk enregistre les accès au bus des deux CPU sur les plages
instrumentées. Un compteur de pertes sur 32 bits précède les enregistrements.
Chaque enregistrement contient le cycle sur 64 bits, le CPU et le sens sur
8 bits chacun, le masque sur 16 bits, puis l’adresse, la valeur et le PC
sur 32 bits, en petit-boutiste.
