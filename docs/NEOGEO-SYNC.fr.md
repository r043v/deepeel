# Synchronisation Neo Geo et état de Top Hunter

Le TAS Top Hunter NGM-046 [9785S](https://tasvideos.org/9785S) compte
43 666 trames. La base TASVideos identifie BizHawk 2.9.1 comme émulateur de
référence. Le pilote de deepeel capture l’état de son cœur MAME 0.252 en DSY3.
Il utilise le BIOS MVS US v2 et une horloge au 1er janvier 2010 (UTC).
Le rejeu m0boy charge un profil post-BIOS à la trame 560. Le runtime conserve
le BIOS pour les appels ultérieurs. Le profil de démarrage est propre à ce film.

## Diagnostic

- Le premier décalage d’une trame au démarrage venait du timing des opérations
  sur bits en registre. Le profil Neo Geo utilise le timing fixe de MAME.
- À la trame 622, un accès MOVE à la VRAM tombait du mauvais côté d’un
  changement de ligne. Le commit m0boy `a68f822` reporte les écritures MOVE
  vers les registres VRAM à deux cycles avant la fin de l’instruction. En cas
  d’égalité, le changement de ligne s’applique en premier. Les 161 images
  des trames 560 à 720 sont alors identiques.
- À la trame 12 068, six MULU.W prenaient au total 78 cycles de moins dans
  m0boy. La trame 12 069 était le premier décrochage durable. Le commit
  `25fc3bd` applique les 54 cycles fixes de MAME à MULU.W et MULS.W, plus
  le coût du mode d’adressage. Le 68000 générique garde le coût variable
  selon l’opérande.
- Le rejeu complet de 43 666 trames a retrouvé la même progression visuelle
  que BizHawk sur des captures toutes les 100 trames, de 600 à 43 600.
  Neuf captures présentent encore des écarts de 3 à 14 pixels. Dans la
  fenêtre dense autour de 12 069, des écarts ponctuels d’image et de WRAM
  subsistent. La comparaison couvre ces échantillons, avec une fenêtre dense
  en DSY3 autour du décrochage.

Les domaines DSY3 comprennent l’image, la VRAM et les palettes, les CPU et
les RAM, les échéances et écritures différées du LSPC, les positions ADPCM et
les accès bus instrumentés. Les captures BizHawk isolées utilisent le
périphérique OpenAL nul. Voir [Neo Geo MVS](NEOGEO.fr.md) pour le lancement et
le format des domaines.

## Couverture et livraison PC

La campagne a classé **68,9 %** des 15 466 496 octets hors catégories suspectes.
Cela comprend 2,3 % de code exécuté naturellement, 66,4 % de données lues et
0,2 % de code prouvé statiquement. Ces résultats proviennent de deepeel.
Le PNG est produit à côté de la couverture fusionnée `coverage.bin`.

Les premiers binaires PC embarquent le jeu et le BIOS. Leur build Release
utilise `-O3` avec GCC, sans PGO ni LTO. Ces exécutables utilisent les
interpréteurs 68000 et Z80. La conversion en C doit partir des débuts
d’instruction enregistrés dans la couverture, avec l’adresse bus et la
banque ROM prises en compte lors du dispatch. Ce profil d’instructions
et le PGO du compilateur hôte sont deux entrées distinctes.

Le LSPC et l’entrée manette sont branchés au frontend SDL2. Le YM2610 fournit
le PCM stéréo, avec les voies FM, SSG et ADPCM. Une comparaison audio
échantillon par échantillon avec BizHawk reste à faire.
